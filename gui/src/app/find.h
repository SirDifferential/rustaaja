#pragma once
#include "project/search.h"
#include <QDialog>
class QLineEdit;
class QCheckBox;
class QLabel;
class QListView;
class QPushButton;
class QComboBox;
namespace rustaaja {
class Browser;
class ResultList;
class FindDialog final : public QDialog {
    Browser &browser;
    QLineEdit *term, *replacement;
    QCheckBox *sensitive, *whole, *otherFiles, *extras;
    QComboBox *scope;
    QPushButton *one, *all, *undoProject, *next, *prev;
    QLabel *status;
    QWidget *replaceRow;
    QListView *list;
    ResultList *model;
    int selected = -1;
    quint64 generation = 0;
    void reset();
    void busy(bool value);
    void find(int direction);
    void navigate(int direction);
    void choose(int row);
    bool compatible();
    void replace(bool every);
    void finish(const QList<Replacement> &changes, int row);
    bool confirm(const QList<Replacement> &changes);
    void hideEvent(QHideEvent *event) override;

  public:
    FindDialog(Browser &browser, QWidget *parent);
    void present(bool replace);
};
} // namespace rustaaja
