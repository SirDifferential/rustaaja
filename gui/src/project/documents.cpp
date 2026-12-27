#include "project/documents.h"
#include "project/art.h"
#include "project/structure.h"
#include <QStringDecoder>
#include <algorithm>
#include <unictype.h>
#include <uniwbrk.h>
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
    if (text.isEmpty())
        return 0;
    QByteArray breaks(text.size(), 0);
    u16_wordbreaks(text.utf16(), text.size(), breaks.data());
    int count = 0;
    bool counted = false;
    for (int i = 0; i < text.size(); ++i) {
        if (breaks[i])
            counted = false;
        char32_t cp = text[i].unicode();
        if (text[i].isHighSurrogate() && i + 1 < text.size()) {
            cp = QChar::surrogateToUcs4(text[i], text[i + 1]);
            ++i;
        }
        if (!counted &&
            (uc_is_property_alphabetic(cp) || uc_is_general_category(cp, UC_CATEGORY_N))) {
            counted = true;
            ++count;
        }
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
int Buffer::position(int byte) const { return normalized(decode(bytes.left(byte))).size(); }
int Buffer::count() const {
    if (!current)
        current = manuscript ? proseWords(bytes, registry) : words(display());
    return *current;
}
int Buffer::manuscriptCount() const {
    // Unregistered files are plain text in the editor, but the manuscript total
    // must use the same prose rules whether or not a file is open.
    if (manuscript)
        return count();
    if (!unregisteredProse)
        unregisteredProse = proseWords(bytes, registry);
    return *unregisteredProse;
}
int Buffer::contribution() const {
    if (!manuscript || !dirty()) {
        knownDelta = 0;
        return 0;
    }
    if (!baseline)
        baseline = proseWords(saved.bytes, registry);
    auto n = count();
    if (n >= 0 && *baseline >= 0)
        knownDelta = n - *baseline;
    return knownDelta;
}
bool Documents::hasAsset(const QString &path) const {
    auto src = files.read(path, 64 * 1024 * 1024);
    if (!src.error.isEmpty() || src.missing)
        return false;
    return !artwork(src.bytes).isNull();
}
void Documents::acceptStyleWrite(const QString &path, const Source &saved) {
    if (auto b = find(path)) {
        rollDay();
        savedWords.net += b->contribution() - b->overnightDelta;
        reset(*b, saved);
    }
}
void Documents::clearStyleHistory(const QStringList &paths) {
    projectReplacement.clear();
    separate();
    for (const auto &path : paths)
        if (auto b = find(path)) {
            clear(b->undo);
            clear(b->redo);
        }
}
void Documents::refreshRegistry() {
    auto buffer = find("markup.toml");
    auto next = Registry::read(
        buffer && buffer->dirty() ? buffer->bytes : files.read("markup.toml", 8388608).bytes);
    if (next == registry)
        return;
    registry = next;
    for (auto &[key, b] : buffers) {
        b.registry = registry;
        b.current.reset();
        b.unregisteredProse.reset();
        b.baseline.reset();
        b.knownDelta = 0;
    }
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
bool Documents::uncertain() const {
    if (savedWords.approximate)
        return true;
    for (auto &[key, b] : buffers)
        if (b.manuscript && (b.count() < 0 || (b.baseline && *b.baseline < 0)))
            return true;
    return false;
}
bool Documents::rollDay() {
    const auto date = localDate();
    if (date == savedWords.date)
        return false;
    // A save after midnight must not credit yesterday's unsaved edits again.
    for (auto &[path, b] : buffers)
        b.overnightDelta = b.contribution();
    savedWords = {date};
    separate();
    return true;
}
qint64 Documents::todayWords() {
    rollDay();
    auto result = savedWords.net;
    for (auto &[path, b] : buffers)
        result += b.contribution() - b.overnightDelta;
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
    b.current.reset();
    b.unregisteredProse.reset();
    b.baseline.reset();
    b.knownDelta = b.overnightDelta = 0;
    b.registry = registry;
    b.deferred.reset();
    ++b.revision;
    separate();
}
Buffer &Documents::load(const QString &path, const Source &source, bool manuscript) {
    auto [it, created] = buffers.try_emplace(path);
    auto &b = it->second;
    if (created || (!b.dirty() && b.saved != source))
        reset(b, source);
    if (!b.dirty() && b.manuscript != manuscript) {
        b.manuscript = manuscript;
        b.current.reset();
        b.unregisteredProse.reset();
        b.baseline.reset();
        b.knownDelta = 0;
    }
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
    return splice(path, b->revision, start, end, bytes, merge);
}
bool Documents::splice(const QString &path, quint64 revision, int start, int end,
                       const QByteArray &bytes, bool merge) {
    auto b = find(path);
    if (!b || revision != b->revision || start < 0 || end < start || end > b->bytes.size() ||
        !editableText(bytes))
        return false;
    auto prior = b->bytes.mid(start, end - start);
    if ((start < b->bytes.size() && (b->bytes[start] & 0xc0) == 0x80) ||
        (end < b->bytes.size() && (b->bytes[end] & 0xc0) == 0x80))
        return false;
    if (prior == bytes)
        return true;
    if (b->bytes.size() - prior.size() + bytes.size() > limit)
        return false;
    rollDay();
    projectReplacement.clear();
    clear(b->redo);
    b->bytes.replace(start, prior.size(), bytes);
    b->current.reset();
    b->unregisteredProse.reset();
    ++b->revision;
    merge = merge && prior.isEmpty() && !bytes.contains('\n') && !bytes.isEmpty();
    // A pending style may have inserted a closing delimiter after the
    // caret. Consecutive typing before that delimiter is one undo step.
    if (merge && typing.isValid() && typing.elapsed() < 1200 && typingPath == path &&
        !b->undo.empty() && start == typingOffset && start >= b->undo.last().offset &&
        start <= b->undo.last().offset + b->undo.last().inserted.size()) {
        auto &change = b->undo.last();
        change.inserted.insert(start - change.offset, bytes);
        used += bytes.size();
    } else {
        b->undo.append({++serial, start, prior, bytes});
        used += b->undo.last().cost();
    }
    separate();
    if (merge) {
        typing.start();
        typingPath = path;
        typingOffset = start + bytes.size();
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
    projectReplacement.clear();
    rollDay();
    auto change = chain.takeLast();
    auto &before = redo ? change.removed : change.inserted;
    auto &after = redo ? change.inserted : change.removed;
    b->bytes.replace(change.offset, before.size(), after);
    b->cursor = b->anchor = b->position(change.offset + after.size());
    ++b->revision;
    b->current.reset();
    b->unregisteredProse.reset();
    (redo ? b->undo : b->redo).append(std::move(change));
    return true;
}
// Keep only the identities of the undo entries. Trimming history or
// reloading a target must never expose an older edit to the batch command.
void Documents::rememberReplacement(const QStringList &paths) {
    projectReplacement.clear();
    for (const auto &path : paths) {
        auto b = find(path);
        if (!b || b->undo.empty()) {
            projectReplacement.clear();
            return;
        }
        projectReplacement.insert(path, b->undo.last().order);
    }
}
bool Documents::canUndoReplacement() {
    for (auto it = projectReplacement.cbegin(); it != projectReplacement.cend(); ++it) {
        auto b = find(it.key());
        if (!b || b->undo.empty() || b->undo.last().order != it.value())
            return false;
    }
    return !projectReplacement.empty();
}
QString Documents::undoReplacement() {
    if (!canUndoReplacement())
        return "Project replacement undo is no longer available.";
    const auto paths = projectReplacement.keys();
    for (const auto &path : paths) {
        auto disk = files.read(path, limit);
        if (!disk.error.isEmpty() || disk != find(path)->saved)
            return path + " changed on disk. No files were undone.";
    }
    // No callbacks or event processing between preflight and the last undo.
    for (const auto &path : paths)
        undo(path);
    return {};
}
Report Documents::sync(bool saving, const Resolve &resolve) {
    Report report;
    rollDay();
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
        savedWords.net += b.contribution() - b.overnightDelta;
        b.overnightDelta = 0;
        b.saved = disk;
        b.deferred.reset();
        if (b.manuscript) {
            if (b.count() >= 0) {
                if (b.baseline && *b.baseline < 0)
                    savedWords.approximate = true;
                b.baseline = b.count();
            } else if (b.baseline && *b.baseline >= 0)
                *b.baseline += b.knownDelta;
        }
        b.knownDelta = 0;
        report.saved << path;
    }
    return report;
}
} // namespace rustaaja

namespace rustaaja {
void Documents::remap(const MutationResult &result) {
    separate();
    projectReplacement.clear();
    rollDay();
    savedWords.net -= result.deletedWords;
    savedWords.approximate |= result.countUnknown;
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
