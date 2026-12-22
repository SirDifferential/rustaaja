#pragma once
#include <QElapsedTimer>
#include <QMimeData>
#include <QTextEdit>
#include <QTextObjectInterface>

namespace probe {
inline constexpr auto sample = R"([epigraph]
The [emphasis]last [strong]green[/strong] light[/emphasis] blinked.
[/epigraph]

A gull lifted from the rail. The ferry rolled out of the bay.

A second line with café, é, 😀 and \[literal\] brackets.

[image src="assets/images/bay.png" layout="fullpage" alt="The bay" /]

[verse]
Water on the stairs
Salt on my sleeve
[/verse]

[pagebreak /]
After midnight.)";

// One entry per projected UTF-16 unit. Both halves of a surrogate and all
// units in a protected escape share the same half-open source interval.
struct Cell {
    int lo, hi;
    QStringList tags, blocks;
    QString marker;
};
struct Projection {
    QString text;
    QList<Cell> cells;
    QString error;
    bool parse(const QByteArray &source, bool raw = false);
    int position(int byte) const;
    int offset(int pos) const;
    bool boundary(int pos) const;
    QStringList affinity(int pos) const;
    QByteArray fragment(const QByteArray &source, int from, int to) const;
};

class Marker final : public QObject, public QTextObjectInterface {
    Q_OBJECT
    Q_INTERFACES(QTextObjectInterface)
  public:
    using QObject::QObject;
    QSizeF intrinsicSize(QTextDocument *, int, const QTextFormat &) override;
    void drawObject(QPainter *, const QRectF &, QTextDocument *, int, const QTextFormat &) override;
};

struct Buffer {
    explicit Buffer(QByteArray data, int limit = 10000, qsizetype budget = 256 * 1024 * 1024);
    QByteArray source, saved;
    struct Change {
        int at, before, after;
        QByteArray removed, added;
        qsizetype cost() const { return sizeof(Change) + removed.size() + added.size(); }
    };
    QList<Change> undo, redo;
    int limit;
    bool grouping = false;
    void record(Change change, bool typing);
    qsizetype bytes = 0, budget;
    int cursor = 0;
    quint64 revision = 0;
    bool dirty() const { return source != saved; }
};

class Editor : public QTextEdit {
    Q_OBJECT
  public:
    explicit Editor(QWidget *parent = nullptr);
    bool attach(Buffer &buffer, bool raw = false);
    bool raw() const { return literal; }
    bool replace(QString value, bool typing = false);
    bool toggle(const QString &tag);
    bool blockStyle();
    bool pasteData(const QMimeData &data);
    void justify(bool on);
    void history(bool redo = false);
    void select(int from, int to);
    void jump(int line);
    const Projection &view() const { return map; }
    QString message;
    QMimeData *createMimeDataFromSelection() const override;
  signals:
    void notice(QString text);

  protected:
    void keyPressEvent(QKeyEvent *) override;
    void inputMethodEvent(QInputMethodEvent *) override;
    void insertFromMimeData(const QMimeData *) override;
    void contextMenuEvent(QContextMenuEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;

  private:
    Buffer *buf = nullptr;
    Projection map;
    bool literal = false, justified = false, rendering = false;
    QString pending;
    quint64 generation = 0;
    bool refuse(QString why);
    void render(int cursor);
    bool commit(int at, int end, const QByteArray &bytes, int cursor, bool typing = false);
    bool edit(const Projection &insert, const QByteArray &bytes, bool typing);
    void decorate(int from, int to);
    bool safeSelection(int a, int b);
    void copyVisible(bool cut = false);
};
} // namespace probe
