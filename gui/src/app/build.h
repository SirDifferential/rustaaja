#pragma once
#include "cli/client.h"
#include "project/delivery.h"
#include <QDialog>
#include <QTimer>
#include <memory>
class QCheckBox;
class QComboBox;
class QLabel;
class QPlainTextEdit;
class QTreeWidget;
class QTreeWidgetItem;
namespace rustaaja {
class Window;
class Browser;
class BuildDialog final : public QDialog {
    Q_OBJECT
    bool wasLocked = false;
    Window &window;
    Browser &browser;
    QComboBox *target, *profile;
    QCheckBox *strict, *partial, *allProfiles;
    QTreeWidget *tree, *issues;
    QLabel *totals, *status, *scope;
    QPlainTextEdit *log;
    QPushButton *validate, *build, *stop, *retry, *openCopy;
    QWidget *options;
    QMap<QString, QStringList> profiles;
    QStringList narrative, back;
    QMap<QString, QTreeWidgetItem *> leaves;
    QMap<QString, int> counts;
    QMap<QString, Entry> inputs;
    Source structure;
    QTimer monitor;
    CliClient *cli = nullptr;
    quint64 counting = 0, revision = 0;
    bool stale = false, current = false, cancelled = false, readOnly = false;
    OutputFile destination, artifact;
    std::shared_ptr<Delivery> copying;
    QStringList selected() const;
    void refresh();
    void updateProfiles();
    void updateSelection();
    void count();
    void invalidate();
    void freeze(bool busy);
    void cancel();
    void finish(const Result &result);
    void copy();
    void navigate(QTreeWidgetItem *item);
    QString choose();
    bool fresh() const;
    void reject() override;

  public:
    explicit BuildDialog(Window &owner);
    void present();
    void submit(bool exporting, QString filename = {});
};
} // namespace rustaaja
