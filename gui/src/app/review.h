#pragma once
#include <QDialog>
#include <QJsonObject>
#include <QMap>
#include <QTimer>
#include <functional>

class QCheckBox;
class QComboBox;
class QLabel;
class QProcess;
class QPushButton;
class QTreeWidget;
class QTreeWidgetItem;

namespace rustaaja {
class Browser;

class ReviewDialog final : public QDialog {
    Q_OBJECT
    Browser &browser;
    QString cli, selectedReport;
    QProcess *process = nullptr;
    QComboBox *runs;
    QCheckBox *allRuns, *correctOnly;
    QPushButton *open, *local, *refresh, *link, *remove, *reopen, *resolve;
    QMap<QString, QPushButton *> decisions;
    QLabel *summary, *coverage, *notice, *detail;
    QTreeWidget *tree, *results;
    QJsonObject run;
    QMap<QString, QJsonObject> scenes;
    QStringList order;
    QMap<QString, QString> names;
    QTimer recount;
    void request(QStringList args, std::function<void(QJsonObject)> done, QString file = {});
    void controls();
    void refreshRuns();
    void listRuns();
    void openRun();
    void display(const QJsonObject &report, bool keepSelection);
    void populateTree();
    void populateResults();
    void describe();
    void navigate(QTreeWidgetItem *item);
    void mark(const QString &action, const QString &decision = {});
    void confirm(bool deleting);

  public:
    ReviewDialog(Browser &browser, QWidget *parent);
    ~ReviewDialog() override;
    void present(const QString &configured);
};
} // namespace rustaaja
