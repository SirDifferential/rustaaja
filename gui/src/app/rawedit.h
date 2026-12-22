#pragma once
#include "project/documents.h"
#include <QTextEdit>
namespace rustaaja {
class RawEdit : public QTextEdit {
    Q_OBJECT
    Documents *store = nullptr;
    QString path;
    bool replacing = false, typing = false;
    void change(int pos, int removed, int added);
    void render();
    void keyPressEvent(QKeyEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;

  protected:
    void insertFromMimeData(const QMimeData *data) override;
    bool canInsertFromMimeData(const QMimeData *data) const override;
    QMimeData *createMimeDataFromSelection() const override;
    void contextMenuEvent(QContextMenuEvent *event) override;

  public:
    RawEdit();
    void remember();
    void bind(Documents *documents, const QString &name, bool locked);
    void history(bool redo);
    void goTo(int line);
    void justify(bool enabled);
    QString filename() const { return path; }
  signals:
    void edited();
    void saveRequested();
    void refused(QString reason);
};
} // namespace rustaaja
