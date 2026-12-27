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

// Only GUI-thread code touches the editor. Each worker sees one immutable
// window of projected text at a time, never a document or buffer pointer.
class LiveSpelling final : public QObject {
    RawEdit &editor;
    QPointer<ProjectDictionary> project;
    std::shared_ptr<SpellingWorker> worker;
    QTimer debounce;
    QFutureWatcher<QList<QPair<int, int>>> watcher;
    quint64 revision = 0, submitted = 0;
    bool busy = false, pending = false, composing = false;
    int typingAt = -1;
    bool enabled() const;
    void submit();
    void apply();
    void projectChanged(bool dictionaryChanged);
    void hideCurrent();

  public:
    explicit LiveSpelling(RawEdit &editor);
    static QThreadPool &pool();
    void schedule();
    void reset();
    void typed();
    void cursorMoved();
    void composition(bool active);
    void setProject(ProjectDictionary *dictionary);
    void addActions(QMenu &menu, QPoint point);
};
} // namespace rustaaja
