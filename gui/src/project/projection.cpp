#include "project/projection.h"
#include "project/documents.h"
#include <QRegularExpression>
#include <QStringDecoder>
#include <QTextBoundaryFinder>
#include <toml++/toml.hpp>
namespace rustaaja {
Registry Registry::read(const QByteArray &source) {
    Registry r;
    r.error = "Check markup.toml and its tag definitions.";
    static const QRegularExpression name("\\A[a-z][a-z0-9_-]*\\z");
    try {
        auto root = toml::parse(source.toStdString());
        auto tags = root.get_as<toml::table>("tags");
        if (!tags || root.size() != 1)
            return r;
        for (auto &[key, node] : *tags) {
            auto tag = QString::fromStdString(std::string(key.str()));
            auto t = node.as_table();
            if (!t || !name.match(tag).hasMatch() || tag == "image" || tag == "pagebreak")
                return r;
            auto kind = (*t)["kind"].value_or(std::string{});
            if (kind == "inline")
                r.inlines.insert(tag);
            else if (kind == "block")
                r.blocks.insert(tag);
            else
                return r;
            if (t->contains("whitespace")) {
                auto mode = (*t)["whitespace"].value_or(std::string{});
                if (mode != "collapse" && !(kind == "block" && mode == "preserve-lines"))
                    return r;
                if (t->size() != 2)
                    return r;
            } else if (t->size() != 1)
                return r;
        }
    } catch (const toml::parse_error &) {
        return r;
    }
    r.error.clear();
    return r;
}
namespace {
QString directive(const QByteArray &token, bool nested, QStringList &assets,
                  QMap<QString, QString> &properties) {
    auto text = QString::fromUtf8(token);
    static const QRegularExpression page(R"(^\[pagebreak[ \t\r\n]*/\]$)");
    if (page.match(text).hasMatch() && !nested)
        return "Page break";
    if (!text.startsWith("[image") || !text.endsWith("/]"))
        return {};
    static const QRegularExpression attr(R"rx([ \t\r\n]+([a-z]+)="((?:[^"\\\p{Cc}]|\\["\\])*)")rx");
    int at = 6;
    QMap<QString, QString> fields;
    while (true) {
        auto m = attr.match(text, at, QRegularExpression::NormalMatch,
                            QRegularExpression::AnchorAtOffsetMatchOption);
        if (!m.hasMatch())
            break;
        if (fields.contains(m.captured(1)))
            return {};
        auto value = m.captured(2);
        value.replace("\\\"", "\"").replace("\\\\", "\\");
        fields.insert(m.captured(1), value);
        at = m.capturedEnd();
    }
    for (; at < text.size() - 2; ++at)
        if (!QString(" \t\r\n").contains(text[at]))
            return {};
    properties = fields;
    auto src = fields.take("src");
    if (!src.startsWith("assets/images/") || !fields.remove("alt"))
        return {};
    for (auto part : src.split('/'))
        if (!ProjectFiles::component(part))
            return {};
    auto layout = fields.value("layout", "inline");
    fields.remove("layout");
    if (layout == "fullpage" && !nested) {
        if (!QStringList{"center", "left", "right", "top", "bottom"}.contains(
                fields.value("crop", "center")))
            return {};
        fields.remove("crop");
    } else if (layout == "inline" || (layout == "fullpage-fit" && !nested)) {
        static const QRegularExpression width(
            R"(^0*(?:[1-9][0-9]?(?:\.[0-9]{1,36}0*)?|100(?:\.0+)?)%$)");
        if (!width.match(fields.value("width", "100%")).hasMatch())
            return {};
        fields.remove("width");
        if (layout == "inline")
            fields.remove("caption");
    } else
        return {};
    if (!fields.empty())
        return {};
    assets << src;
    return "Image · " + src.section('/', -1);
}
int tokenEnd(const QByteArray &s, int at) {
    bool quoted = false;
    for (int i = at + 1; i < s.size(); ++i) {
        if (quoted && s[i] == '\\') {
            ++i;
            continue;
        }
        if (s[i] == '"')
            quoted = !quoted;
        if (!quoted && s[i] == ']')
            return i;
    }
    return -1;
}
} // namespace
bool Projection::parse(const QByteArray &s, const Registry &registry, QList<TagToken> *tokens) {
    *this = {};
    if (!registry.error.isEmpty()) {
        error = registry.error;
        return false;
    }
    QList<int> active;
    int i = 0;
    auto fail = [&](QString why) {
        error = QString("Line %1 · %2").arg(s.left(i).count('\n') + 1).arg(why);
        return false;
    };
    if (s.size() > 8388608)
        return fail("Scene exceeds the editor size limit");
    if (!editableText(s) || s.startsWith("\xef\xbb\xbf") || QString::fromUtf8(s).toUtf8() != s)
        return fail("Expected UTF-8 without BOM");
    QStringList tags, blocks;
    QList<int> opened, blockContent;
    int meaningful = 0;
    auto add = [&](QStringView part, int end, const QString &marker = QString()) {
        for (QChar c : part) {
            text += c;
            cells.append(Cell{i, end, tags, blocks, marker});
            if (c != ' ' && c != '\t' && c != '\n')
                ++meaningful;
        }
        i = end;
    };
    cells.reserve(qMin(qsizetype(65536), s.size()));
    text.reserve(s.size());
    int lineStart = 0, sourceLine = 0;
    while (i < s.size()) {
        char ch = s[i];
        if (ch == '\n' || (ch == '\r' && i + 1 < s.size() && s[i + 1] == '\n')) {
            if (!tags.empty() && std::all_of(s.cbegin() + sourceLine, s.cbegin() + i,
                                             [](char c) { return c == ' ' || c == '\t'; }))
                return fail("Inline style crosses a blank line");
            add(u"\n", i + (ch == '\n' ? 1 : 2));
            sourceNewlines.append(i - 1);
            lineStart = text.size();
            sourceLine = i;
            continue;
        }
        if (static_cast<unsigned char>(ch) < 32 && ch != '\t')
            return fail("Unsupported control character");
        if (ch == '\\') {
            int n = s.mid(i, 4) == "\\..." ? 3 : s.mid(i, 3) == "\\--" ? 2 : 1;
            if (n == 1 && (i + 1 == s.size() || !QByteArray("[]\\\"'").contains(s[i + 1])))
                return fail("Invalid escape");
            add(QString::fromUtf8(s.mid(i + 1, n)), i + 1 + n);
            continue;
        }
        if (ch == ']')
            return fail("Unescaped closing bracket");
        if (ch == '[') {
            int close = tokenEnd(s, i);
            if (close < 0)
                return fail("Missing closing bracket");
            QByteArray token = s.mid(i, close - i + 1);
            bool closing = token.startsWith("[/");
            int prefix = closing ? 2 : 1;
            QString name = decode(token.mid(prefix, token.size() - prefix - 1));
            if (tags.size() + blocks.size() >= 256 && !closing)
                return fail("Nesting limit reached");
            if (tokens && (registry.inlines.contains(name) || registry.blocks.contains(name)))
                tokens->append({name, i + prefix, closing});
            if (registry.inlines.contains(name)) {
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
            while (next < s.size() && (s[next] == ' ' || s[next] == '\t'))
                ++next;
            if (!tags.empty() || !QStringView(text).mid(lineStart).trimmed().isEmpty() ||
                (next < s.size() && s[next] != '\n' && s[next] != '\r'))
                return fail("Unknown style or structural item outside its own line");
            int start = i;
            while (start > 0 && (s[start - 1] == ' ' || s[start - 1] == '\t'))
                --start;
            if (i - start != text.size() - lineStart)
                return fail("Expected a separate line");
            text.truncate(lineStart);
            cells.resize(lineStart);
            i = start;
            if (registry.blocks.contains(name)) {
                if (closing) {
                    if (blocks.empty() || blocks.last() != name)
                        return fail("Mismatched block");
                    if (blockContent.takeLast() == meaningful)
                        return fail("Empty block");
                    blocks.removeLast();
                    // The newline before a closing delimiter represents the
                    // newline after it, unless the delimiter ends the file.
                    if (next == s.size() && text.endsWith('\n')) {
                        text.chop(1);
                        cells.removeLast();
                        --lineStart;
                    }
                    auto &span = spans[active.takeLast()];
                    span.last = text.size();
                    span.stop = next;
                } else {
                    active << spans.size();
                    spans.append({name, start, int(text.size()), 0, 0});
                    blocks << name;
                    blockContent << meaningful;
                }
                i = next;
                if (i < s.size()) {
                    i += s[i] == '\r' ? 2 : 1;
                    sourceNewlines.append(i - 1);
                }
                sourceLine = i;
                continue;
            }
            QMap<QString, QString> fields;
            auto marker = directive(token, !blocks.isEmpty(), assets, fields);
            if (!fields.isEmpty())
                images.insert(text.size(), fields);
            if (marker.isEmpty())
                return fail("Unknown style or invalid directive");
            add(u"\ufffc", next, marker);
            continue;
        }
        int start = i;
        while (i < s.size() && static_cast<unsigned char>(s[i]) >= 32 &&
               (!QByteArrayView("[]\\").contains(s[i])))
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
    for (auto &span : spans)
        span.last = qMin(span.last, int(text.size()));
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
    // Qt reports no grapheme boundaries for an empty line, but the caret
    // between its two surrounding newlines is a valid insertion point.
    if (start == end)
        return true;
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
    p = qBound(0, p, int(cells.size()));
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

QByteArray escapeProse(QString text) {
    return text.replace("\\", "\\\\").replace("[", "\\[").replace("]", "\\]").toUtf8();
}
// Extend a selected edge only through an enclosing inline span. Never
// reconstruct unselected paragraphs or hidden block delimiters.
int leftEdge(const Projection &map, int a) {
    while (a > 0 && !map.affinity(a).isEmpty())
        --a;
    return a;
}
int rightEdge(const Projection &map, int b) {
    while (b < map.cells.size() && !map.affinity(b).isEmpty())
        ++b;
    return b;
}
int startByte(const Projection &map, int a) {
    int lo = map.cells[a].lo;
    for (auto &t : map.cells[a].tags)
        lo -= t.size() + 2;
    return lo;
}
int endByte(const Projection &map, int b) {
    int hi = map.cells[b - 1].hi;
    for (auto &t : map.cells[b - 1].tags)
        hi += t.size() + 3;
    return hi;
}
bool sameRegion(const Projection &map, int a, int b) {
    for (int i = a; i < b; ++i) {
        if (i >= map.cells.size() || !map.cells[i].marker.isEmpty() ||
            map.cells[i].blocks != map.cells[a].blocks)
            return false;
        if (i > a && map.cells[i - 1].hi < map.cells[i].lo && endByte(map, i) < startByte(map, i))
            return false;
    }
    return true;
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

QString Projection::prose(int from, int to) const {
    auto out = text.mid(from, to < 0 ? -1 : to - from);
    return out.replace(QChar::ObjectReplacementCharacter, ' ');
}
int Projection::location(const QByteArray &s, int line, int column) const {
    int at = 0;
    while (--line > 0) {
        auto i = s.indexOf('\n', at);
        if (i < 0)
            return text.size();
        at = i + 1;
    }
    while (--column > 0 && at < s.size() && s[at] != '\n' && s[at] != '\r') {
        do {
            ++at;
        } while (at < s.size() && (s[at] & 0xc0) == 0x80);
    }
    return position(at);
}
int proseWords(const QByteArray &source, const Registry &registry) {
    Projection p;
    return p.parse(source, registry) ? words(p.prose()) : -1;
}
} // namespace rustaaja
