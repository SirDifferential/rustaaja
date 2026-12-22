#include "editor.h"
#include <QRegularExpression>
#include <QStringDecoder>
#include <QTextBoundaryFinder>

namespace probe {
namespace {
// The probe intentionally supports the sample registries and a narrow,
// fully checked directive form. Everything else stays available in raw mode.
QString directive(const QByteArray &token) {
    if (token == "[pagebreak /]")
        return "Page break";
    static const QRegularExpression image(
        R"rx(^\[image[ \t\r\n]+src="assets/images/([a-zA-Z0-9_-]+\.(?:png|jpe?g))"[ \t\r\n]+layout="fullpage"[ \t\r\n]+alt="[^"\\\x00-\x1f]*"(?:[ \t\r\n]+crop="(?:center|left|right|top|bottom)")?[ \t\r\n]*/\]$)rx");
    auto m = image.match(QString::fromUtf8(token));
    return m.hasMatch() ? "Image · " + m.captured(1) : QString();
}
} // namespace
bool Projection::parse(const QByteArray &s, bool raw) {
    *this = {};
    int i = 0;
    auto fail = [&](QString why) {
        error = QString("Byte %1 · %2").arg(i).arg(why);
        return false;
    };
    if (s.startsWith("\xef\xbb\xbf") || QString::fromUtf8(s).toUtf8() != s)
        return fail("Expected UTF-8 without BOM");
    QStringList tags, blocks;
    QList<int> opened, blockContent;
    int meaningful = 0;
    auto add = [&](QStringView part, int end, const QString &marker = QString()) {
        for (QChar c : part) {
            text += c;
            cells.append(Cell{i, end, tags, blocks, marker});
            if (!c.isSpace())
                ++meaningful;
        }
        i = end;
    };
    cells.reserve(s.size());
    text.reserve(s.size());
    int lineStart = 0;
    while (i < s.size()) {
        char ch = s[i];
        if (ch == '\n' || (ch == '\r' && i + 1 < s.size() && s[i + 1] == '\n')) {
            if (!raw && !tags.isEmpty() && QStringView(text).mid(lineStart).trimmed().isEmpty())
                return fail("Inline style crosses a blank line");
            add(u"\n", i + (ch == '\n' ? 1 : 2));
            lineStart = text.size();
            continue;
        }
        if (static_cast<unsigned char>(ch) < 32 && ch != '\t')
            return fail("Unsupported control character");
        if (!raw && ch == '\\') {
            int n = s.mid(i, 4) == "\\..." ? 3 : s.mid(i, 3) == "\\--" ? 2 : 1;
            if (n == 1 && (i + 1 == s.size() || !QByteArray("[]\\\"'").contains(s[i + 1])))
                return fail("Invalid escape");
            add(QString::fromUtf8(s.mid(i + 1, n)), i + 1 + n);
            continue;
        }
        if (!raw && ch == ']')
            return fail("Unescaped closing bracket");
        if (!raw && ch == '[') {
            int close = s.indexOf(']', i);
            if (close < 0)
                return fail("Missing closing bracket");
            QByteArray token = s.mid(i, close - i + 1);
            bool closing = token.startsWith("[/");
            int prefix = closing ? 2 : 1;
            QString name = QString::fromUtf8(token.mid(prefix, token.size() - prefix - 1));
            if (tags.size() + blocks.size() >= 256 && !closing)
                return fail("Nesting limit reached");
            if (name == "emphasis" || name == "strong") {
                if (closing) {
                    if (tags.isEmpty() || tags.last() != name)
                        return fail("Mismatched inline tag");
                    if (opened.takeLast() == text.size())
                        return fail("Empty inline style");
                    tags.removeLast();
                } else {
                    tags.append(name);
                    opened.append(text.size());
                }
                i = close + 1;
                continue;
            }
            int next = close + 1;
            if (!tags.isEmpty() || (i && s[i - 1] != '\n') ||
                (next < s.size() && s[next] != '\n' && s.mid(next, 2) != "\r\n"))
                return fail("Unknown tag or structural item outside its own line");
            if (name == "epigraph" || name == "verse") {
                if (closing) {
                    if (blocks.isEmpty() || blocks.last() != name)
                        return fail("Mismatched block");
                    if (blockContent.takeLast() == meaningful)
                        return fail("Empty block");
                    blocks.removeLast();
                } else {
                    blocks.append(name);
                    blockContent.append(meaningful);
                }
                i = next;
                if (s.mid(i, 2) == "\r\n")
                    i += 2;
                else if (i < s.size() && s[i] == '\n')
                    ++i;
                continue;
            }
            QString marker = directive(token);
            if (marker.isEmpty() || !blocks.isEmpty())
                return fail("Unsupported or malformed directive");
            add(u"\ufffc", next, marker);
            continue;
        }
        int start = i;
        while (i < s.size() && static_cast<unsigned char>(s[i]) >= 32 &&
               (raw || !QByteArrayView("[]\\").contains(s[i])))
            ++i;
        if (i == start)
            ++i; // horizontal tab
        // Preserve U+FEFF inside the scene even if it starts a lexical chunk.
        QStringDecoder decoder(QStringDecoder::Utf8, QStringConverter::Flag::ConvertInitialBom);
        QString chunk = decoder(QByteArrayView(s).sliced(start, i - start));
        i = start;
        for (int j = 0; j < chunk.size();) {
            QChar c = chunk[j];
            if (c == QChar::ParagraphSeparator || c == QChar::LineSeparator ||
                c == QChar::ObjectReplacementCharacter)
                return fail("Unsupported Qt document separator or object character");
            int units = c.isHighSurrogate() ? 2 : 1;
            int count = units == 2 ? 4 : c.unicode() < 128 ? 1 : c.unicode() < 2048 ? 2 : 3;
            add(QStringView(chunk).mid(j, units), i + count);
            j += units;
        }
    }
    if (!tags.isEmpty() || !blocks.isEmpty())
        return fail("Unclosed style");
    return true;
}

bool Projection::boundary(int p) const {
    if (p < 0 || p > cells.size())
        return false;
    if (!p || p == cells.size())
        return true;
    if (cells[p - 1].hi > cells[p].lo)
        return false;
    int start = text.lastIndexOf('\n', p - 1) + 1;
    int end = text.indexOf('\n', p);
    QTextBoundaryFinder finder(QTextBoundaryFinder::Grapheme,
                               QStringView(text).mid(start, end < 0 ? -1 : end - start));
    finder.setPosition(p - start);
    return finder.isAtBoundary();
}
int Projection::position(int byte) const {
    auto it = std::lower_bound(cells.begin(), cells.end(), byte,
                               [](const Cell &c, int b) { return c.hi <= b; });
    int p = it - cells.begin();
    while (p > 0 && !boundary(p))
        --p;
    return p;
}
QStringList Projection::affinity(int p) const {
    if (p <= 0 || p >= cells.size())
        return {};
    auto common = cells[p - 1].tags;
    const auto &right = cells[p].tags;
    int n = 0;
    while (n < common.size() && n < right.size() && common[n] == right[n])
        ++n;
    // Adjacent equal-name spans are separate if a close and reopen intervene.
    int gap = cells[p].lo - cells[p - 1].hi;
    for (int k = n; k < common.size(); ++k)
        gap -= common[k].size() + 3;
    for (int k = n; k < right.size(); ++k)
        gap -= right[k].size() + 2;
    while (n > 0 && gap > 0) {
        --n;
        gap -= 2 * common[n].size() + 5;
    }
    if (gap > 0)
        return {};
    return common.mid(0, n);
}
int Projection::offset(int p) const {
    if (cells.isEmpty())
        return 0;
    auto shared = affinity(p);
    if (p == cells.size()) {
        int at = cells.last().hi;
        for (auto &tag : cells.last().tags)
            at += tag.size() + 3;
        return at;
    }
    int at = cells[p].lo;
    for (int k = shared.size(); k < cells[p].tags.size(); ++k)
        at -= cells[p].tags[k].size() + 2;
    return at;
}

// Reconstruct a balanced inline fragment, retaining original escape and EOL bytes.
QByteArray Projection::fragment(const QByteArray &source, int a, int b) const {
    QByteArray result;
    QStringList stack;
    for (int i = a; i <= b; ++i) {
        auto next = i == b ? QStringList{} : cells[i].tags;
        int keep = 0;
        while (keep < stack.size() && keep < next.size() && stack[keep] == next[keep])
            ++keep;
        for (int k = stack.size() - 1; k >= keep; --k)
            result += "[/" + stack[k].toUtf8() + "]";
        for (int k = keep; k < next.size(); ++k)
            result += "[" + next[k].toUtf8() + "]";
        stack = next;
        if (i < b && (i == a || cells[i].lo != cells[i - 1].lo))
            result.append(source.constData() + cells[i].lo, cells[i].hi - cells[i].lo);
    }
    return result;
}
} // namespace probe
