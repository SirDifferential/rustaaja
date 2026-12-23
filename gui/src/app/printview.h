#pragma once
#include <QDialog>
#include <QTimer>
class QComboBox;
class QLabel;
class QTextEdit;
namespace rustaaja {
class Browser;
class PrintView final : public QDialog {
    Browser &browser;
    QComboBox *profiles;
    QLabel *status;
    QTextEdit *view;
    QTimer debounce;
    QString scene;
    void render();
    void resizeEvent(QResizeEvent *event) override;

  public:
    PrintView(Browser &browser, QWidget *parent);
    void present();
};
} // namespace rustaaja
