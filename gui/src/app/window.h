#pragma once
#include "app/session.h"
#include "app/settings.h"
#include "cli/client.h"
#include <QFileSystemWatcher>
#include <QMainWindow>
#include <QTimer>
class QSplitter;
class QLabel;
class QListWidget;
class QPushButton;
namespace rustaaja {
struct Mutation;
class Browser;
class PrintView;
class BuildDialog;
class Window : public QMainWindow {
    friend class BuildDialog;
    BuildDialog *buildDialog = nullptr;
    QAction *buildAction;
    bool compiling = false;
    Session session;
    Settings settings;
    QString overrideCli, root, pending;
    CliClient *client = nullptr;
    Browser *browser = nullptr;
    PrintView *printView = nullptr;
    QSplitter *split;
    QLabel *emblem, *heading, *detail, *caption, *folder, *empty;
    QListWidget *recent;
    QPushButton *cancelCreation;
    QAction *refreshProject = nullptr;
    QMenu *history;
    QAction *createAction, *openAction, *preferences;
    QMenu *editMenu;
    QAction *saveAction;
    QLabel *manuscript, *counts, *positionLabel, *timeLabel;
    QTimer debounce, recount, poll, autosave, checkpoint, ticker;
    QFileSystemWatcher watcher;
    bool syncing = false, recheck = false;
    QString timeError;
    QMenu *projectMenu;
    bool unsafeStructure = false;
    void attachStructure();
    void mutate(Mutation request);
    void setupEditor(QMenu *file);
    void configureEditor();
    void startEditor();
    void authorTools();
    void manageStyles();
    void insertImage();
    void watch();
    void updateCounts();
    void updateTime();
    void saveTime();
    bool sync(bool saving, bool closing = false);
    void refresh();
    void apply();
    void enter(QString path, bool created = false);
    void run(bool create);
    void finished(const Result &result);
    void notice(QString text);
    void closeEvent(QCloseEvent *event) override;
    void changeEvent(QEvent *event) override;

  public:
    explicit Window(QString cli = {});
    ~Window() override;
    bool openProject(QString path, bool create = false);
    void setDirty(bool dirty);
};
} // namespace rustaaja
