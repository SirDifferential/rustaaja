#pragma once
#include "project/projection.h"
#include <QDate>
#include <QElapsedTimer>
#include <map>
#include <optional>

namespace rustaaja {
struct MutationResult;
QString decode(const QByteArray &bytes);
bool editableText(const QByteArray &bytes);
int words(const QString &text);
struct Change {
    quint64 order;
    int offset;
    QByteArray removed, inserted;
    int cost() const { return sizeof(Change) + removed.size() + inserted.size(); }
};
struct Buffer {
    Source saved;
    QByteArray bytes;
    quint64 revision = 0;
    int cursor = 0, anchor = 0, scroll = 0;
    bool manuscript = false, crlf = false;
    QList<Change> undo, redo;
    std::optional<Source> deferred;
    bool dirty() const { return bytes != saved.bytes; }
    int offset(int position) const;
    QString display() const;
    int position(int byte) const;
    Registry registry;
    mutable std::optional<int> baseline, current, unregisteredProse;
    mutable int knownDelta = 0;
    int overnightDelta = 0;
    int count() const;
    int manuscriptCount() const;
    int contribution() const;
};

enum class Decision { Overwrite, Discard, Cancel };
using Resolve = std::function<Decision(const QString &, const Source &)>;
struct Report {
    QStringList saved, reloaded, errors;
    bool cancelled = false;
    bool ok() const { return !cancelled && errors.isEmpty(); }
};
struct DailyWords {
    QDate date;
    qint64 net = 0;
    bool approximate = false;
};
class Documents {
    const ProjectFiles &files;
    std::map<QString, Buffer> buffers;
    quint64 serial = 0;
    QMap<QString, quint64> projectReplacement;
    qint64 budget = 256 * 1024 * 1024, used = 0;
    DailyWords savedWords;
    std::function<QDate()> localDate;
    int steps = 10000;
    QElapsedTimer typing;
    QString typingPath;
    int typingOffset = -1;
    void trim();
    void clear(QList<Change> &history);
    void reset(Buffer &b, const Source &source);

  public:
    Registry registry;
    explicit Documents(const ProjectFiles &files, DailyWords saved = {},
                       std::function<QDate()> date = QDate::currentDate)
        : files(files), savedWords(saved), localDate(std::move(date)) {
        rollDay();
        refreshRegistry();
    }
    void refreshRegistry();
    void acceptStyleWrite(const QString &path, const Source &saved);
    void clearStyleHistory(const QStringList &paths);
    bool hasAsset(const QString &path) const;
    bool rollDay();
    DailyWords committedWords() {
        rollDay();
        return savedWords;
    }
    bool uncertain() const;
    bool splice(const QString &path, quint64 revision, int start, int end, const QByteArray &bytes,
                bool merge = false);
    Buffer *find(const QString &path);
    Buffer &load(const QString &path, const Source &source, bool manuscript);
    bool edit(const QString &path, int position, int removed, const QString &inserted,
              bool merge = false);
    bool undo(const QString &path, bool redo = false);
    void rememberReplacement(const QStringList &paths);
    bool canUndoReplacement();
    QString undoReplacement();
    void remap(const MutationResult &result);
    void continueTyping(int byte) { typingOffset = byte; }
    void separate() { typing.invalidate(); }
    bool fitsHistory(qint64 cost) const { return cost <= budget; }
    void limits(int count, qint64 bytes);
    QStringList dirty() const;
    qint64 todayWords();
    Report sync(bool saving, const Resolve &resolve);
};

class ProjectTime {
    const ProjectFiles &files;
    QElapsedTimer timer;
    std::function<qint64()> now;
    Source disk;
    qint64 base = 0, start = 0;
    QString problem;
    DailyWords savedWords;

  public:
    explicit ProjectTime(const ProjectFiles &files, std::function<qint64()> clock = {});
    qint64 total() const;
    DailyWords dailyWords() const { return savedWords; }
    QString checkpoint(DailyWords words);
    QString checkpoint() { return checkpoint(savedWords); }
    QString error() const { return problem; }
};
} // namespace rustaaja
