#pragma once
#include <QFutureWatcher>
#include <QPointer>
#include <QThreadPool>
#include <QTimer>
#include <memory>

class QMenu;

namespace rustaaja {
class RawEdit;
class ProjectDictionary;
class SpellingWorker;

// Only GUI-thread code touches the editor. The worker sees immutable
// projected text, never a document or buffer pointer.
class LiveSpelling final : public QObject {
    enum class Step { None, Previous, Next };
    RawEdit &editor;
    QPointer<ProjectDictionary> project;
    std::shared_ptr<SpellingWorker> worker;
    QTimer debounce;
    QFutureWatcher<QList<QPair<int, int>>> watcher, fileWatcher;
    quint64 revision = 0, submitted = 0;
    quint64 fileRevision = 1, scanned = 0;
    Step requested = Step::None;
    bool busy = false, pending = false, composing = false;
    int typingAt = -1;
    bool enabled() const;
    void submit();
    void continueWork();
    void navigate();
    void apply();
    void projectChanged(bool dictionaryChanged);
    void hideCurrent();

  public:
    explicit LiveSpelling(RawEdit &editor);
    static QThreadPool &pool();
    void schedule();
    void step(bool forward);
    void cancelStep() { requested = Step::None; }
    void reset();
    void typed();
    void cursorMoved();
    void composition(bool active);
    void setProject(ProjectDictionary *dictionary);
    void addActions(QMenu &menu, QPoint point);
};
} // namespace rustaaja
