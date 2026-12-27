#pragma once
#include <QFutureWatcher>
#include <QThreadPool>
#include <QTimer>
#include <memory>

namespace rustaaja {
class RawEdit;
class SpellingWorker;

// Only GUI-thread code touches the editor. Each worker sees one immutable
// window of projected text at a time, never a document or buffer pointer.
class LiveSpelling final : public QObject {
    RawEdit &editor;
    std::shared_ptr<SpellingWorker> worker;
    QTimer debounce;
    QFutureWatcher<QList<QPair<int, int>>> watcher;
    quint64 revision = 0, submitted = 0;
    bool busy = false, pending = false, composing = false;
    int typingAt = -1;
    bool enabled() const;
    void submit();
    void apply();
    void hideCurrent();

  public:
    explicit LiveSpelling(RawEdit &editor);
    static QThreadPool &pool();
    void schedule();
    void reset();
    void typed();
    void cursorMoved();
    void composition(bool active);
    void reloadDictionary();
};
} // namespace rustaaja
