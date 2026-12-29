#pragma once
#include "project/styles.h"
#include <QTextEdit>
#include <QTextObjectInterface>
class QSyntaxHighlighter;
namespace rustaaja {
class Marker final : public QObject, public QTextObjectInterface {
    Q_OBJECT
    Q_INTERFACES(QTextObjectInterface)
  public:
    using QObject::QObject;
    QSizeF intrinsicSize(QTextDocument *, int, const QTextFormat &) override;
    void drawObject(QPainter *, const QRectF &, QTextDocument *, int, const QTextFormat &) override;
};

class ProjectDictionary;
class LiveSpelling;
class RawEdit : public QTextEdit {
    Q_OBJECT
    Documents *store = nullptr;
    QString path;
    bool replacing = false, typing = false;
    QSyntaxHighlighter *highlight;
    LiveSpelling *spelling;
    Projection map;
    quint64 generation = 0;
    bool formatted = false, preferFormatted = true;
    QString temporaryModePath;
    bool light = false;
    QColor page = Qt::black;
    QString pending, continuation;
    Buffer *buffer() const { return store ? store->find(path) : nullptr; }
    void indentParagraph(const QTextBlock &block);
    void decorate(int from, int to);
    void showProjection(int anchor, int cursor);
    void select(int from, int to);
    bool safeSelection(int a, int b);
    bool refuse(QString why);
    bool commit(int at, int end, const QByteArray &bytes, int cursor, const QString &expected,
                bool group = false);
    bool edit(const Projection &insert, const QByteArray &bytes, bool typing);
    bool blockStyle(const QString &tag);
    QMimeData *semanticCopy() const;
    void semanticKey(QKeyEvent *event);
    void inputMethodEvent(QInputMethodEvent *event) override;
    void change(int pos, int removed, int added);
    void render(bool useFormatted);
    int wheelDelta = 0;
    void zoomBy(int steps);
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;

  protected:
    void insertFromMimeData(const QMimeData *data) override;
    bool canInsertFromMimeData(const QMimeData *data) const override;
    QMimeData *createMimeDataFromSelection() const override;
    void contextMenuEvent(QContextMenuEvent *event) override;

  public:
    RawEdit();
    void setSpellingProject(ProjectDictionary *project);
    void stepSpelling(bool forward, bool acrossFiles = false);
    void setDisplayText(const QString &text);
    void setPageColor(QColor color);
    void remember();
    bool isProse() const { return buffer() && buffer()->manuscript; }
    Registry registry() const { return buffer() ? buffer()->registry : Registry{}; }
    QMap<QString, EditorHighlight> colors;
    void pageBreak();
    bool insertDirective(QByteArray bytes);
    void directiveProperties();
    bool isFormatted() const { return formatted; }
    bool mode(bool useFormatted);
    // Search results and diagnostics can reveal markup without changing the preference.
    bool revealMode(bool useFormatted);
    bool replace(QString value, bool typing = false);
    bool toggle(const QString &tag);
    void cut();
    void copy();
    void copyVisible(bool cut = false);
    bool pasteData(const QMimeData &data);
    int selectedWords() const;
    int lineCount() const;
    int sourceLine() const;
    const Projection &view() const { return map; }
    void bind(Documents *documents, const QString &name, bool locked);
    void history(bool redo);
    void goTo(int line);
    bool selectSourceRange(qint64 start, qint64 end);
    void justify(bool enabled);
    QString filename() const { return path; }
  signals:
    void modeChanged(QString reason);
    void edited();
    void zoomChanged(int pointSize);
    void saveRequested();
    void imageRequested();
    void spellingNavigationRequested(bool forward, bool acrossFiles);
    void refused(QString reason);
};
} // namespace rustaaja
