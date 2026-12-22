#include "project/documents.h"
#include "project/structure.h"
#include <QStringDecoder>
#include <QTextBoundaryFinder>
#include <algorithm>
namespace rustaaja {
QString decode(const QByteArray &bytes) {
    QStringDecoder decoder(QStringDecoder::Utf8, QStringConverter::Flag::ConvertInitialBom);
    return decoder(bytes);
}
bool editableText(const QByteArray &bytes) {
    if (!bytes.isValidUtf8())
        return false;
    for (int i = 0; i < bytes.size(); ++i) {
        auto c = static_cast<unsigned char>(bytes[i]);
        if (c < 32 && c != '\n' && c != '\t' &&
            !(c == '\r' && i + 1 < bytes.size() && bytes[i + 1] == '\n'))
            return false;
    }
    return !bytes.contains("\xef\xb7\x90") && !bytes.contains("\xef\xb7\x91");
}
int words(const QString &text) {
    QTextBoundaryFinder finder(QTextBoundaryFinder::Word, text);
    int count = 0;
    while (finder.isAtBoundary()) {
        if (finder.boundaryReasons().testFlag(QTextBoundaryFinder::StartOfItem))
            ++count;
        if (finder.toNextBoundary() < 0)
            break;
    }
    return count;
}
namespace {
QString normalized(QString s) {
    return s.replace("\r\n", "\n").replace(QChar::ParagraphSeparator, '\n');
}
constexpr int limit = 8 * 1024 * 1024;
} // namespace
QString Buffer::display() const { return normalized(decode(bytes)); }
// Qt counts UTF-16 units and treats CRLF as a single paragraph separator.
int Buffer::offset(int position) const {
    auto text = decode(bytes);
    int end = position;
    if (position < 0 || end > text.size())
        return -1;
    if (bytes.contains("\r\n")) {
        for (int i = 0; i < end; ++i) {
            if (text[i] == '\r')
                ++end;
            if (end > text.size())
                return -1;
        }
    }
    if (end < text.size() && text[end].isLowSurrogate())
        return -1;
    return QStringView(text).first(end).toUtf8().size();
}
int Buffer::contribution() const {
    if (!manuscript || !dirty())
        return 0;
    if (!delta)
        delta = words(decode(bytes)) - words(decode(saved.bytes));
    return *delta;
}
Buffer *Documents::find(const QString &path) {
    auto it = buffers.find(path);
    return it == buffers.end() ? nullptr : &it->second;
}
QStringList Documents::dirty() const {
    QStringList out;
    for (const auto &[path, b] : buffers)
        if (b.dirty())
            out << path;
    return out;
}
qint64 Documents::sessionWords() const {
    auto result = committed;
    for (auto &[path, b] : buffers)
        result += b.contribution();
    return result;
}
void Documents::clear(QList<Change> &history) {
    for (auto &c : std::as_const(history))
        used -= c.cost();
    history.clear();
}
void Documents::limits(int count, qint64 bytes) {
    steps = std::max(1, count);
    budget = std::max<qint64>(0, bytes);
    trim();
}
void Documents::trim() {
    for (auto &[path, b] : buffers) {
        while (b.undo.size() + b.redo.size() > steps) {
            auto &chain = b.undo.empty() ? b.redo : b.undo;
            used -= chain.takeFirst().cost();
        }
    }
    // Oldest undo or farthest redo can be dropped without breaking a chain.
    while (used > budget) {
        QList<Change> *oldest = nullptr;
        for (auto &[path, b] : buffers)
            for (auto chain : {&b.undo, &b.redo})
                if (!chain->empty() && (!oldest || chain->first().order < oldest->first().order))
                    oldest = chain;
        if (!oldest)
            break;
        used -= oldest->takeFirst().cost();
    }
}
void Documents::reset(Buffer &b, const Source &source) {
    clear(b.undo);
    clear(b.redo);
    b.saved = source;
    b.bytes = source.bytes;
    b.crlf = b.bytes.contains("\r\n");
    b.delta.reset();
    b.deferred.reset();
    ++b.revision;
    separate();
}
Buffer &Documents::load(const QString &path, const Source &source, bool manuscript) {
    auto [it, created] = buffers.try_emplace(path);
    auto &b = it->second;
    if (created || (!b.dirty() && b.saved != source))
        reset(b, source);
    if (!b.dirty())
        b.manuscript = manuscript;
    return b;
}
bool Documents::edit(const QString &path, int position, int removed, const QString &inserted,
                     bool merge) {
    auto b = find(path);
    if (!b || removed < 0 || !inserted.isValidUtf16())
        return false;
    int start = b->offset(position), end = removed ? b->offset(position + removed) : start;
    if (start < 0 || end < start)
        return false;
    auto bytes = inserted.toUtf8();
    if (!editableText(bytes))
        return false;
    if (b->crlf && !bytes.contains("\r\n"))
        bytes.replace("\n", "\r\n");
    auto prior = b->bytes.mid(start, end - start);
    if (prior == bytes)
        return true;
    if (b->bytes.size() - prior.size() + bytes.size() > limit)
        return false;
    clear(b->redo);
    b->bytes.replace(start, prior.size(), bytes);
    b->delta.reset();
    ++b->revision;
    merge = merge && !removed && !bytes.contains('\n') && !bytes.isEmpty();
    if (merge && typing.isValid() && typing.elapsed() < 1200 && typingPath == path &&
        !b->undo.empty() && b->undo.last().offset + b->undo.last().inserted.size() == start) {
        b->undo.last().inserted += bytes;
        used += bytes.size();
    } else {
        b->undo.append({++serial, start, position, prior, bytes});
        used += b->undo.last().cost();
    }
    separate();
    if (merge) {
        typing.start();
        typingPath = path;
    }
    trim();
    return true;
}
bool Documents::undo(const QString &path, bool redo) {
    separate();
    auto b = find(path);
    if (!b)
        return false;
    auto &chain = redo ? b->redo : b->undo;
    if (chain.isEmpty())
        return false;
    auto change = chain.takeLast();
    auto &before = redo ? change.removed : change.inserted;
    auto &after = redo ? change.inserted : change.removed;
    b->bytes.replace(change.offset, before.size(), after);
    b->cursor = b->anchor = change.position + normalized(decode(after)).size();
    ++b->revision;
    b->delta.reset();
    (redo ? b->undo : b->redo).append(std::move(change));
    return true;
}
Report Documents::sync(bool saving, const Resolve &resolve) {
    Report report;
    separate();
    for (auto it = buffers.begin(); it != buffers.end();) {
        auto &[path, b] = *it++;
        bool write = saving;
        if (saving && !b.dirty())
            continue;
        auto disk = files.read(path, limit);
        if (!disk.error.isEmpty()) {
            report.errors << path + " — " + disk.error;
            if (!b.dirty()) {
                reset(b, {});
                report.reloaded << path;
                buffers.erase(path);
            }
            continue;
        }
        if (disk != b.saved) {
            if (!saving && b.dirty() && b.deferred == disk)
                continue;
            auto answer = b.dirty() ? resolve(path, disk) : Decision::Discard;
            if (answer == Decision::Cancel) {
                b.deferred = disk;
                report.cancelled = true;
                continue;
            }
            if (answer == Decision::Overwrite)
                write = true;
            else {
                reset(b, disk);
                report.reloaded << path;
                if (disk.missing || !editableText(disk.bytes))
                    buffers.erase(path);
                continue;
            }
        }
        if (!write || !b.dirty())
            continue;
        auto error = files.write(path, b.bytes, disk);
        if (!error.isEmpty()) {
            report.errors << path + " — " + error;
            continue;
        }
        committed += b.contribution();
        b.saved = disk;
        b.deferred.reset();
        b.delta.reset();
        report.saved << path;
    }
    return report;
}
} // namespace rustaaja

namespace rustaaja {
void Documents::remap(const MutationResult &result) {
    separate();
    committed -= result.deletedWords;
    auto old = std::move(buffers);
    buffers.clear();
    for (auto &[path, b] : old) {
        auto dest = mapped(path, result.moved);
        if (dest.isEmpty() || (path == "structure.toml" && result.manifestChanged)) {
            clear(b.undo);
            clear(b.redo);
        } else
            buffers.emplace(dest, std::move(b));
    }
}
} // namespace rustaaja
