#include "project/search.h"
#include <QTextBoundaryFinder>
#include <toml++/toml.hpp>
#include <unicase.h>
#include <uniwbrk.h>

namespace rustaaja {
namespace {
constexpr int limit = 8 * 1024 * 1024;
// Full Unicode folding can expand a scalar (e.g. ß to ss). Only accept
// matches whose two ends correspond to actual source boundaries.
QString fold(const QString &source, QList<int> *positions = nullptr) {
    QString out;
    out.reserve(source.size());
    if (positions)
        positions->reserve(source.size() + 1);
    for (int i = 0; i < source.size();) {
        if (positions)
            positions->append(i);
        auto ch = source[i];
        if (ch.unicode() < 128) {
            out += ch.toLower();
            ++i;
            continue;
        }
        int units = ch.isHighSurrogate() ? 2 : 1;
        uint16_t small[16];
        size_t length = 16;
        auto data = u16_casefold(source.utf16() + i, units, nullptr, nullptr, small, &length);
        if (!data)
            throw QString("Unicode case folding failed.");
        out += QString::fromUtf16(reinterpret_cast<const char16_t *>(data), length);
        if (data != small)
            std::free(data);
        if (positions)
            while (positions->size() < out.size())
                positions->append(-1);
        i += units;
    }
    if (positions)
        positions->append(source.size());
    return out;
}
bool binaryName(const QString &path) {
    static const QSet<QString> binary = {"jpg", "jpeg", "png", "gif", "webp", "bmp", "ttf",
                                         "otf", "svg",  "pdf", "zip", "epub", "odt"};
    return binary.contains(path.section('.', -1).toLower());
}
void scan(Search &search, int index, const QString &needle) {
    auto &file = search.files[index];
    auto &q = search.query;
    Projection map;
    if (file.formatted) {
        if (!map.parse(file.bytes, search.registry)) {
            file.skipped = map.error;
            return;
        }
        file.visible = map.text;
    } else
        file.visible = decode(file.bytes).replace("\r\n", "\n");
    const auto &text = file.visible;
    QList<int> positions;
    const auto haystack = q.sensitive ? text : fold(text, &positions);
    QByteArray words;
    if (q.whole && !text.isEmpty()) {
        words.resize(text.size());
        u16_wordbreaks(text.utf16(), text.size(), words.data());
    }
    QTextBoundaryFinder grapheme(QTextBoundaryFinder::Grapheme, text);
    auto boundary = [&](int p) {
        if (p < 0)
            return false;
        if (!p || p == text.size())
            return true;
        if (q.whole && !words[p])
            return false;
        if (file.formatted && map.cells[p - 1].hi > map.cells[p].lo)
            return false;
        grapheme.setPosition(p);
        return grapheme.isAtBoundary();
    };
    int line = 1, previous = 0;
    for (int at = 0; (at = haystack.indexOf(needle, at)) >= 0;) {
        int next = at + needle.size();
        int a = q.sensitive ? at : positions[at], b = q.sensitive ? next : positions[next];
        if (!boundary(a) || !boundary(b) ||
            (file.formatted &&
             QStringView(text).mid(a, b - a).contains(QChar::ObjectReplacementCharacter))) {
            ++at;
            continue;
        }
        int start = file.formatted ? map.cells[a].lo : a;
        if (file.formatted)
            line += QByteArrayView(file.bytes).sliced(previous, start - previous).count('\n');
        else
            line += QStringView(text).mid(previous, start - previous).count('\n');
        previous = start;
        search.hits.append({index, a, b, line});
        at = next;
    }
}
QStringList commonStyles(const Projection &map, int from, int to) {
    auto tags = map.cells[from].tags;
    tags.removeDuplicates();
    for (int i = from + 1; i < to && !tags.empty(); ++i) {
        const auto &next = map.cells[i].tags;
        tags.removeIf([&](auto &tag) { return !next.contains(tag); });
    }
    return tags;
}
using Matches = QList<Hit>;
QByteArray prose(const SearchFile &file, const Registry &registry, const Matches &matches,
                 const QString &literal) {
    Projection map;
    if (!map.parse(file.bytes, registry))
        throw map.error;
    auto escaped = escapeProse(literal);
    if (file.bytes.contains("\r\n"))
        escaped.replace("\n", "\r\n");
    QByteArray source = file.bytes;
    if (!escaped.isEmpty() && matches.size() > limit / escaped.size())
        throw QString("Replacement exceeds the editor size limit.");
    QString expected;
    QByteArray result;
    int previous = 0, visible = 0;
    // Serialize each affected enclosing inline span once. Unrelated source
    // slices (including block delimiters and directives) pass through verbatim.
    for (int i = 0; i < matches.size();) {
        int first = leftEdge(map, matches[i].start);
        int last = rightEdge(map, matches[i].end);
        auto lo = startByte(map, first);
        result.append(file.bytes.constData() + previous, lo - previous);
        // Preserve the original delimiters (including adjacent equal
        // styles) whenever each match is a contiguous source slice.
        int stop = i;
        bool direct = !escaped.isEmpty();
        do {
            const auto &hit = matches[stop++];
            if (!sameRegion(map, hit.start, hit.end))
                throw QString("Match crosses a structural boundary.");
            if (hit.end > last)
                last = rightEdge(map, hit.end);
            for (int p = hit.start + 1; p < hit.end; ++p)
                if (map.cells[p - 1].hi < map.cells[p].lo)
                    direct = false;
            expected += QStringView(file.visible).mid(visible, hit.start - visible);
            expected += literal;
            visible = hit.end;
            if (expected.size() > limit)
                throw QString("Replacement exceeds the editor size limit.");
        } while (stop < matches.size() && matches[stop].start < last);
        if (direct) {
            previous = lo;
            for (; i < stop; ++i) {
                const auto &hit = matches[i];
                result.append(file.bytes.constData() + previous,
                              map.cells[hit.start].lo - previous);
                result += escaped;
                previous = map.cells[hit.end - 1].hi;
            }
            continue;
        }
        Projection fragment;
        int pos = first;
        auto keep = [&](int end) {
            while (pos < end)
                fragment.cells << map.cells[pos++];
        };
        do {
            auto hit = matches[i++];
            keep(hit.start);
            if (!escaped.isEmpty()) {
                source += escaped;
                fragment.cells.append({int(source.size() - escaped.size()),
                                       int(source.size()),
                                       commonStyles(map, hit.start, hit.end),
                                       {},
                                       {}});
            }
            pos = hit.end;
        } while (i < stop);
        keep(last);
        result += fragment.fragment(source, 0, fragment.cells.size());
        if (result.size() > limit)
            throw QString("Replacement exceeds the editor size limit.");
        previous = endByte(map, last);
    }
    result += file.bytes.mid(previous);
    expected += QStringView(file.visible).mid(visible);
    Projection check;
    if (!check.parse(result, registry))
        throw check.error;
    if (check.text != expected)
        throw QString("Replacement changes unrelated text.");
    return result;
}
QByteArray raw(const SearchFile &file, const Matches &matches, const QString &literal) {
    auto original = decode(file.bytes);
    auto insert = literal.toUtf8();
    if (file.bytes.contains("\r\n"))
        insert.replace("\n", "\r\n");
    QByteArray result;
    int pos = 0, offset = 0;
    auto advance = [&](int end) {
        while (pos < end) {
            if (original[offset] == '\r')
                ++offset;
            ++offset;
            ++pos;
        }
    };
    for (auto &hit : matches) {
        int start = offset;
        advance(hit.start);
        result += QStringView(original).mid(start, offset - start).toUtf8();
        result += insert;
        if (result.size() > limit)
            throw QString("Replacement exceeds the editor size limit.");
        advance(hit.end);
    }
    result += QStringView(original).mid(offset).toUtf8();
    return result;
}
} // namespace
void Search::add(Documents &docs, const QString &path, bool manuscript, bool formatted) {
    SearchFile file;
    file.path = path;
    file.manuscript = manuscript;
    file.formatted = formatted;
    if (auto b = docs.find(path)) {
        file.revision = b->revision;
        file.disk = b->saved;
        file.bytes = b->bytes;
    }
    files << file;
}
void Search::run() {
    if (!error.isEmpty())
        return;
    if (query.text.isEmpty() || !query.text.isValidUtf16()) {
        error = "Enter text to find.";
        return;
    }
    ProjectFiles disk(root);
    try {
        const auto needle = query.sensitive ? query.text : fold(query.text);
        for (int i = 0; i < files.size(); ++i) {
            auto &file = files[i];
            if (!file.revision && inventory.value(file.path).type != Entry::File) {
                file.disk.error = "Missing or blocked file";
            } else if (!file.revision) {
                file.disk = disk.read(file.path, limit);
                file.bytes = file.disk.bytes;
            }
            if (file.disk.missing)
                file.skipped = "File missing";
            else if (!file.disk.error.isEmpty())
                file.skipped = file.disk.error;
            else if (!editableText(file.bytes) || binaryName(file.path))
                file.skipped = "Not editable UTF-8 text";
            else
                scan(*this, i, needle);
            if (!file.skipped.isEmpty()) {
                ++skipped;
                hits.append({i, -1, -1, 0});
            }
        }
    } catch (const QString &why) {
        error = why;
    }
}
QString Search::check(const ProjectFiles &disk, Documents &docs, int only) const {
    if (root != disk.path())
        return "Project changed. Search again.";
    ProjectFiles current(root);
    auto entries = current.scan().entries;
    for (const QString key : {"structure.toml", "markup.toml", "book.toml"})
        if (entries.value(key) != inventory.value(key))
            return key + " changed. Search again.";
    auto definitions = docs.find("markup.toml");
    if (registry != docs.registry ||
        (definitions && definitions->dirty() && Registry::read(definitions->bytes) != registry))
        return "Markup definitions changed. Search again.";
    for (int i = 0; i < files.size(); ++i) {
        if (only >= 0 && only != i)
            continue;
        auto &file = files[i];
        if (entries.value(file.path) != inventory.value(file.path))
            return file.path + " changed. Search again.";
        auto b = docs.find(file.path);
        if ((file.revision && (!b || file.revision != b->revision)) ||
            (!file.revision && b && b->revision != 1) ||
            (b && (b->bytes != file.bytes || b->saved != file.disk)))
            return file.path + " changed in the editor. Search again.";
        if (file.skipped.isEmpty() && current.read(file.path, limit) != file.disk)
            return file.path + " changed on disk. Search again.";
    }
    return {};
}
QList<Replacement> Search::plan(QString replacement, int single, QString &problem) const {
    QList<Replacement> changes;
    problem = error;
    replacement.replace("\r\n", "\n");
    if (!problem.isEmpty())
        return {};
    if (!replacement.isValidUtf16() || !editableText(replacement.toUtf8())) {
        problem = "Invalid replacement text.";
        return {};
    }
    for (int i = single < 0 ? 0 : single; i < hits.size();) {
        auto index = hits[i].file;
        auto &file = files[index];
        if (hits[i].start < 0) {
            if (single >= 0)
                break;
            ++i;
            continue;
        }
        Matches matches;
        do {
            auto hit = hits[i++];
            if (QStringView(file.visible).mid(hit.start, hit.end - hit.start) != replacement)
                matches.append(hit);
        } while (single < 0 && i < hits.size() && hits[i].file == index);
        if (matches.empty()) {
            if (single >= 0)
                break;
            continue;
        }
        try {
            auto bytes = file.formatted ? prose(file, registry, matches, replacement)
                                        : raw(file, matches, replacement);
            if (bytes.size() > limit || !editableText(bytes))
                throw QString("Invalid or oversized replacement.");
            if (bytes != file.bytes) {
                QString warning;
                if (file.manuscript && !file.formatted) {
                    Projection check;
                    if (!check.parse(bytes, registry))
                        warning = check.error;
                }
                if (!file.manuscript && file.path.endsWith(".toml") &&
                    !file.path.startsWith("other-files/")) {
                    try {
                        (void)toml::parse(bytes.toStdString());
                    } catch (const toml::parse_error &e) {
                        warning =
                            QString("TOML syntax error at line %1").arg(e.source().begin.line);
                    }
                }
                // One minimal source edit per document, aligned to complete
                // UTF-8 scalars and CRLF pairs for the existing undo stack.
                int at = 0, tail = 0;
                while (at < bytes.size() && at < file.bytes.size() && bytes[at] == file.bytes[at])
                    ++at;
                while (at && ((at < bytes.size() && (bytes[at] & 0xc0) == 0x80) ||
                              (at < file.bytes.size() && (file.bytes[at] & 0xc0) == 0x80)))
                    --at;
                while (tail < bytes.size() - at && tail < file.bytes.size() - at &&
                       bytes[bytes.size() - 1 - tail] == file.bytes[file.bytes.size() - 1 - tail])
                    ++tail;
                while (tail && (bytes[bytes.size() - tail] & 0xc0) == 0x80)
                    --tail;
                if (tail && bytes.size() > tail && bytes[bytes.size() - tail - 1] == '\r')
                    --tail;
                if (at && bytes[at - 1] == '\r')
                    --at;
                changes.append({index, int(matches.size()), at, int(file.bytes.size()) - tail,
                                bytes.mid(at, bytes.size() - at - tail), warning});
            }
        } catch (const QString &why) {
            problem = file.path + " — " + why;
            return {};
        }
        if (single >= 0)
            break;
    }
    return changes;
}
QString Search::apply(const ProjectFiles &disk, Documents &docs, const QList<Replacement> &changes,
                      QStringList &completed) const {
    completed.clear();
    auto stale = check(disk, docs);
    if (!stale.isEmpty())
        return stale;
    qint64 cost = 0;
    for (auto &c : changes)
        cost += sizeof(Change) + c.end - c.at + c.bytes.size();
    if (!docs.fitsHistory(cost))
        return "Replacement exceeds the undo budget. Reduce the selection or increase the budget.";
    for (auto &c : changes) {
        const auto &file = files[c.file];
        auto &b = docs.load(file.path, file.disk, file.manuscript);
        if (!docs.splice(file.path, b.revision, c.at, c.end, c.bytes))
            return "Stopped before " + file.path + ".";
        completed << file.path;
    }
    return {};
}
} // namespace rustaaja
