#pragma once
#include "app/session.h"
#include "app/settings.h"
#include "cli/client.h"
#include <QMainWindow>
class QSplitter;
class QLabel;
class QListWidget;
class QPushButton;
namespace rustaaja {
class Browser;
class Window : public QMainWindow {
    Session session;
    Settings settings;
    QString overrideCli, root, pending;
    CliClient *client = nullptr;
    Browser *browser = nullptr;
    QSplitter *split;
    QLabel *emblem, *heading, *detail, *caption, *folder, *empty;
    QListWidget *recent;
    QPushButton *check;
    QMenu *history;
    QAction *createAction, *openAction, *preferences;
    void refresh();
    void apply();
    void enter(QString path);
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
