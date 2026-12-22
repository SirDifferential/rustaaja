#include "editor.h"
#include <QAbstractTextDocumentLayout>
#include <QApplication>
#include <QClipboard>
#include <QFontDatabase>
#include <QInputMethodEvent>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QMenu>
#include <QPainter>
#include <QRegularExpression>
#include <QScrollBar>
#include <QTextBlock>
#include <QTimer>

namespace probe {
static constexpr int objectType = QTextFormat::UserObject + 1;
static constexpr auto mime = "application/x-rustaaja-semantic+json";
QSizeF Marker::intrinsicSize(QTextDocument *doc, int, const QTextFormat &f) {
    QFontMetricsF m(doc->defaultFont());
    return {m.horizontalAdvance(f.stringProperty(QTextFormat::UserProperty)) + 24, m.height() + 10};
}
void Marker::drawObject(QPainter *p, const QRectF &rect, QTextDocument *doc, int,
                        const QTextFormat &f) {
    p->save();
    p->setFont(doc->defaultFont());
    p->setPen(QColor("#91dbd6"));
    p->setBrush(QColor("#103c43"));
    p->drawRoundedRect(rect.adjusted(1, 1, -1, -1), 5, 5);
    p->drawText(rect, Qt::AlignCenter, f.stringProperty(QTextFormat::UserProperty));
    p->restore();
}

Buffer::Buffer(QByteArray data, int limit, qsizetype budget)
    : source(data), saved(data), limit(limit), budget(budget) {}
void Buffer::record(Change change, bool typing) {
    for (auto &c : redo)
        bytes -= c.cost();
    redo.clear();
    source.replace(change.at, change.removed.size(), change.added);
    cursor = change.after;
    ++revision;
    if (typing && grouping && !undo.isEmpty() && change.removed.isEmpty() &&
        undo.last().removed.isEmpty() && undo.last().at + undo.last().added.size() == change.at) {
        auto &prev = undo.last();
        prev.added += change.added;
        prev.after = cursor;
        bytes += change.added.size();
    } else {
        bytes += change.cost();
        undo.append(std::move(change));
    }
    grouping = typing;
    while (!undo.isEmpty() && (bytes > budget || undo.size() > limit))
        bytes -= undo.takeFirst().cost();
}

Editor::Editor(QWidget *parent) : QTextEdit(parent) {
    setAcceptRichText(false);
    setAcceptDrops(false);
    setAutoFormatting(AutoNone);
    setUndoRedoEnabled(false);
    setAccessibleName("Scene editor");
    setFont(QFont(QFontDatabase::hasFamily("Sitka Text") ? "Sitka Text" : "DejaVu Serif", 14));
    setStyleSheet("QTextEdit{background:#000;color:#83df99;border:none;selection-background-color:#"
                  "336a8f;selection-color:#efffeb;}");
    document()->setDocumentMargin(24);
    document()->documentLayout()->registerHandler(objectType, new Marker(this));
    connect(this, &QTextEdit::cursorPositionChanged, this, [this] {
        if (!rendering && buf) {
            pending.clear();
            buf->grouping = false;
            buf->cursor = textCursor().position();
        }
    });
    // An unexpected native mutation must never become canonical source.
    connect(document(), &QTextDocument::contentsChange, this, [this](int, int removed, int added) {
        if (!rendering && buf && (removed || added)) {
            QTimer::singleShot(0, this, [this] {
                if (!buf)
                    return;
                render(buf->cursor);
                refuse("Unsupported native edit discarded. Use a semantic command.");
            });
        }
    });
}
bool Editor::refuse(QString why) {
    message = why;
    emit notice(message);
    return false;
}
bool Editor::attach(Buffer &b, bool raw) {
    Projection next;
    if (!next.parse(b.source, raw))
        return refuse(next.error + " · Check raw source.");
    int cursor = b.cursor;
    if (buf == &b && literal != raw) {
        int p = textCursor().position();
        cursor = next.position(p == map.text.size() ? b.source.size() : map.offset(p));
    }
    buf = &b;
    generation = b.revision;
    buf->grouping = false;
    pending.clear();
    map = std::move(next);
    literal = raw;
    render(cursor);
    return true;
}
void Editor::select(int from, int to) {
    QTextCursor c(document());
    c.setPosition(from);
    c.setPosition(to, QTextCursor::KeepAnchor);
    setTextCursor(c);
}
static QColor shade(const QString &tag) {
    if (tag == "epigraph")
        return QColor("#253044");
    if (tag == "verse")
        return QColor("#28203d");
    if (tag == "strong")
        return QColor("#624127");
    return QColor("#174639");
}
static QTextCharFormat cellFormat(const Cell &cell) {
    QTextCharFormat f;
    auto stack = cell.blocks + cell.tags;
    if (!stack.isEmpty()) {
        f.setBackground(shade(stack.last()));
        f.setToolTip(stack.join(" › "));
        if (stack.size() > 1) {
            f.setUnderlineStyle(QTextCharFormat::SingleUnderline);
            f.setUnderlineColor(shade(stack[stack.size() - 2]).lighter(260));
        }
    }
    if (!cell.marker.isEmpty()) {
        f.setObjectType(objectType);
        f.setProperty(QTextFormat::UserProperty, cell.marker);
    }
    return f;
}
void Editor::decorate(int from, int to) {
    QTextCursor c(document());
    if (literal) {
        static const QRegularExpression tag(R"(\[[^\]\n]+\])");
        auto matches = tag.globalMatch(map.text);
        QTextCharFormat f;
        f.setForeground(QColor("#85baff"));
        while (matches.hasNext()) {
            auto m = matches.next();
            c.setPosition(m.capturedStart());
            c.setPosition(m.capturedEnd(), QTextCursor::KeepAnchor);
            c.setCharFormat(f);
        }
        return;
    }
    for (int i = from; i < to;) {
        auto &a = map.cells[i];
        int j = i + 1;
        while (j < to && map.cells[j].tags == a.tags && map.cells[j].blocks == a.blocks &&
               map.cells[j].marker == a.marker)
            ++j;
        if (!a.tags.isEmpty() || !a.blocks.isEmpty() || !a.marker.isEmpty()) {
            c.setPosition(i);
            c.setPosition(j, QTextCursor::KeepAnchor);
            c.setCharFormat(cellFormat(a));
        }
        i = j;
    }
}
void Editor::render(int pos) {
    rendering = true;
    int y = verticalScrollBar()->value();
    document()->setLayoutEnabled(false);
    setPlainText(map.text);
    setUndoRedoEnabled(false);
    QTextCursor all(document());
    all.select(QTextCursor::Document);
    QTextBlockFormat f;
    f.setAlignment(justified && !literal ? Qt::AlignJustify : Qt::AlignLeft);
    all.setCharFormat(QTextCharFormat());
    all.setBlockFormat(f);
    if (!literal) {
        for (auto block = document()->begin(); block.isValid(); block = block.next()) {
            int p = block.position();
            if (p >= map.cells.size() || map.cells[p].blocks.isEmpty())
                continue;
            QTextBlockFormat background;
            background.setBackground(shade(map.cells[p].blocks.last()));
            QTextCursor(block).mergeBlockFormat(background);
        }
    }
    decorate(0, map.text.size());
    document()->setLayoutEnabled(true);
    pos = qBound(0, pos, int(map.text.size()));
    while (pos > 0 && !map.boundary(pos))
        --pos;
    select(pos, pos);
    buf->cursor = pos;
    verticalScrollBar()->setValue(y);
    rendering = false;
}
void Editor::justify(bool on) {
    justified = on;
    if (buf)
        render(textCursor().position());
}
void Editor::jump(int line) {
    int i = 0;
    while (--line > 0) {
        i = buf->source.indexOf('\n', i);
        if (i < 0) {
            i = buf->source.size();
            break;
        }
        ++i;
    }
    int p = map.position(i);
    select(p, p);
    ensureCursorVisible();
}

bool Editor::safeSelection(int a, int b) {
    if (!buf || generation != buf->revision)
        return refuse("Source changed. Reload this scene.");
    if (!map.boundary(a) || !map.boundary(b))
        return refuse("Select a complete character or escape.");
    return true;
}
bool Editor::commit(int at, int end, const QByteArray &bytes, int cursor, bool typing) {
    if (!buf || generation != buf->revision || at < 0 || end < at || end > buf->source.size())
        return refuse("Stale source range. Reload the scene.");
    QByteArray candidate = buf->source;
    candidate.replace(at, end - at, bytes);
    Projection next;
    if (!next.parse(candidate, literal))
        return refuse(next.error + " · Edit in raw mode.");
    if (candidate == buf->source)
        return true;
    buf->record({at, textCursor().position(), cursor, buf->source.mid(at, end - at), bytes},
                typing);
    generation = buf->revision;
    map = std::move(next);
    render(cursor);
    ensureCursorVisible();
    return true;
}

void Editor::history(bool redo) {
    if (!buf || generation != buf->revision)
        return;
    auto &from = redo ? buf->redo : buf->undo;
    auto &to = redo ? buf->undo : buf->redo;
    if (from.isEmpty())
        return;
    auto &c = from.last();
    auto &add = redo ? c.added : c.removed;
    auto &remove = redo ? c.removed : c.added;
    QByteArray candidate = buf->source;
    candidate.replace(c.at, remove.size(), add);
    Projection next;
    if (!next.parse(candidate, literal)) {
        refuse("Switch to raw mode to undo this change.");
        return;
    }
    buf->source = std::move(candidate);
    generation = ++buf->revision;
    buf->grouping = false;
    pending.clear();
    map = std::move(next);
    render(redo ? c.after : c.before);
    to.append(from.takeLast());
}

static QByteArray escape(QString text) {
    return text.replace("\\", "\\\\").replace("[", "\\[").replace("]", "\\]").toUtf8();
}
bool Editor::replace(QString value, bool typing) {
    if (!buf)
        return false;
    value.replace("\r\n", "\n");
    if (!value.isValidUtf16())
        return refuse("Invalid Unicode input.");
    QByteArray bytes = literal ? value.toUtf8() : escape(value);
    if (buf->source.contains("\r\n"))
        bytes.replace("\n", "\r\n");
    Projection insert;
    if (!insert.parse(bytes, literal))
        return refuse(insert.error);
    return edit(insert, bytes, typing);
}

// Extend a selected edge only through an enclosing inline span. Never
// reconstruct unselected paragraphs or hidden block delimiters.
static int leftEdge(const Projection &map, int a) {
    while (a > 0 && !map.affinity(a).isEmpty())
        --a;
    return a;
}
static int rightEdge(const Projection &map, int b) {
    while (b < map.cells.size() && !map.affinity(b).isEmpty())
        ++b;
    return b;
}
static int startByte(const Projection &map, int a) {
    int lo = map.cells[a].lo;
    for (auto &t : map.cells[a].tags)
        lo -= t.size() + 2;
    return lo;
}
static int endByte(const Projection &map, int b) {
    int hi = map.cells[b - 1].hi;
    for (auto &t : map.cells[b - 1].tags)
        hi += t.size() + 3;
    return hi;
}
static bool sameRegion(const Projection &map, int a, int b) {
    for (int i = a; i < b; ++i) {
        if (!map.cells[i].marker.isEmpty() || map.cells[i].blocks != map.cells[a].blocks)
            return false;
        if (i > a && map.cells[i - 1].hi < map.cells[i].lo && endByte(map, i) < startByte(map, i))
            return false;
    }
    return true;
}
bool Editor::edit(const Projection &insert, const QByteArray &bytes, bool typing) {
    int a = textCursor().selectionStart(), b = textCursor().selectionEnd();
    if (!safeSelection(a, b))
        return false;
    int cursor = a + insert.text.size();
    int pos = a == map.cells.size() ? buf->source.size() : map.offset(a);
    if (literal)
        return commit(pos, map.offset(b), bytes, cursor, typing);
    if (a != b && !sameRegion(map, a, b)) {
        if (b == a + 1 && !map.cells[a].marker.isEmpty() && bytes.isEmpty())
            return commit(map.cells[a].lo, map.cells[a].hi, {}, a);
        return refuse("Select a single marker to remove it. Edit block boundaries in raw mode.");
    }
    auto inherited = map.affinity(a);
    if (a == b && a == map.cells.size() && map.offset(a) < pos)
        return refuse("The final line closes a block. Add a line in raw mode.");
    if (a == b && pending.isEmpty() && typing && !bytes.isEmpty() && !bytes.contains('\n') &&
        (a == 0 || map.cells[a - 1].marker.isEmpty()) &&
        (a == map.cells.size() || map.cells[a].marker.isEmpty())) {
        // Ordinary typing updates the native layout locally. Keep a single active map.
        auto extra = insert.cells;
        for (auto &c : extra) {
            c.lo += pos;
            c.hi += pos;
            c.tags = inherited;
            if (a < map.cells.size())
                c.blocks = map.cells[a].blocks;
        }
        buf->record({pos, a, cursor, {}, bytes}, true);
        generation = buf->revision;
        for (int j = a; j < map.cells.size(); ++j) {
            map.cells[j].lo += bytes.size();
            map.cells[j].hi += bytes.size();
        }
        map.text.insert(a, insert.text);
        for (int j = 0; j < extra.size(); ++j)
            map.cells.insert(a + j, extra[j]);
        rendering = true;
        auto c = textCursor();
        c.insertText(insert.text, cellFormat(extra.first()));
        setTextCursor(c);
        rendering = false;
        return true;
    }
    QByteArray added = bytes;
    if (!pending.isEmpty() && !bytes.isEmpty()) {
        if (insert.text.trimmed().isEmpty())
            return refuse("Type a non-space character to start a style.");
        auto tag = pending.toUtf8();
        pending.clear();
        if (!inherited.contains(QString::fromUtf8(tag)))
            added = "[" + tag + "]" + added + "[/" + tag + "]";
    }
    if (a == b) {
        if (!inherited.isEmpty() && insert.text == "\n" && a > 0 && map.text[a - 1] == '\n' &&
            map.cells[a - 1].tags == inherited && map.cells[a].tags == inherited) {
            int first = leftEdge(map, a), last = rightEdge(map, a);
            auto split = map.fragment(buf->source, first, a - 1) +
                         buf->source.mid(map.cells[a - 1].lo, pos - map.cells[a - 1].lo) + added +
                         map.fragment(buf->source, a, last);
            return commit(startByte(map, first), endByte(map, last), split, cursor);
        }
        return commit(pos, pos, added, cursor);
    }
    // Within one continuous inline range, only replace the selected bytes.
    if (!added.isEmpty() && !inherited.isEmpty() && inherited == map.affinity(b)) {
        bool internal = true;
        for (int i = a; i < b; ++i)
            if (map.cells[i].tags != inherited)
                internal = false;
        if (internal)
            return commit(pos, map.offset(b), added, cursor);
    }
    int first = leftEdge(map, a), last = rightEdge(map, b);
    auto replacement =
        map.fragment(buf->source, first, a) + added + map.fragment(buf->source, b, last);
    return commit(startByte(map, first), endByte(map, last), replacement, cursor);
}

bool Editor::toggle(const QString &tag) {
    if (literal || (tag != "strong" && tag != "emphasis"))
        return refuse("Choose an inline style in formatted mode.");
    int a = textCursor().selectionStart(), b = textCursor().selectionEnd();
    if (!safeSelection(a, b))
        return false;
    if (a == b) {
        pending = pending == tag ? QString() : tag;
        return true;
    }
    if (!sameRegion(map, a, b) || map.text.mid(a, b - a).trimmed().isEmpty())
        return refuse("Select prose in one block.");
    bool remove = true;
    for (int i = a; i < b; ++i)
        if (!map.text[i].isSpace() && !map.cells[i].tags.contains(tag))
            remove = false;
    int first = leftEdge(map, a), last = rightEdge(map, b);
    int lo = startByte(map, first), hi = endByte(map, last);
    // Edit only a temporary tag stack per selected unit. The raw slices,
    // including escaped tokens, are reused by the balanced serializer.
    QList<QStringList> before;
    int lineEnd = a;
    bool hasText = false;
    for (int i = a; i < b; ++i) {
        auto &tags = map.cells[i].tags;
        before.append(tags);
        tags.removeAll(tag);
        if (i >= lineEnd) {
            lineEnd = i;
            while (lineEnd < b && map.text[lineEnd] != '\n')
                ++lineEnd;
            hasText = !QStringView(map.text).mid(i, lineEnd - i).trimmed().isEmpty();
        }
        if (!remove && hasText)
            tags.prepend(tag);
    }
    QByteArray result = map.fragment(buf->source, first, last);
    for (int i = a; i < b; ++i)
        map.cells[i].tags = before[i - a];
    bool ok = commit(lo, hi, result, b);
    if (ok)
        select(a, b);
    return ok;
}
bool Editor::blockStyle() {
    int a = textCursor().selectionStart(), b = textCursor().selectionEnd();
    if (literal || !safeSelection(a, b) || map.text.isEmpty())
        return false;
    if (a >= map.text.size())
        return refuse("Choose a prose paragraph.");
    auto blank = [](QChar c) { return c == ' ' || c == '\t'; };
    auto emptyLine = [&](int start) {
        while (start < map.text.size() && blank(map.text[start]))
            ++start;
        return start == map.text.size() || map.text[start] == '\n';
    };
    while (a > 0 && map.text[a - 1] != '\n')
        --a;
    while (a > 0) {
        int prev = a - 1;
        while (prev > 0 && map.text[prev - 1] != '\n')
            --prev;
        if (emptyLine(prev) || !sameRegion(map, prev, a + 1))
            break;
        a = prev;
    }
    if (b > a && map.text[b - 1] == '\n')
        --b;
    while (b < map.text.size()) {
        if (map.text[b] == '\n' && (emptyLine(b + 1) || !sameRegion(map, b, b + 2)))
            break;
        ++b;
    }
    if (a >= b || !sameRegion(map, a, b) || map.text.mid(a, b - a).trimmed().isEmpty())
        return refuse("Choose a prose paragraph.");
    int lo = startByte(map, a), hi = endByte(map, b);
    QByteArray nl = buf->source.contains("\r\n") ? "\r\n" : "\n";
    return commit(lo, hi, "[epigraph]" + nl + buf->source.mid(lo, hi - lo) + nl + "[/epigraph]", b);
}

QMimeData *Editor::createMimeDataFromSelection() const {
    auto *data = new QMimeData;
    int a = textCursor().selectionStart(), b = textCursor().selectionEnd();
    if (!buf || generation != buf->revision || !map.boundary(a) || !map.boundary(b))
        return data;
    QString plain = map.text.mid(a, b - a);
    if (!literal)
        plain.remove(QChar::ObjectReplacementCharacter);
    data->setText(plain);
    if (!literal && a != b && sameRegion(map, a, b)) {
        auto fragment = map.fragment(buf->source, a, b);
        data->setData(mime,
                      QJsonDocument(QJsonObject{{"v", 1}, {"source", QString::fromUtf8(fragment)}})
                          .toJson(QJsonDocument::Compact));
    }
    return data;
}
void Editor::copyVisible(bool cut) {
    if (!textCursor().hasSelection())
        return;
    auto data = createMimeDataFromSelection();
    if (data->text().isEmpty()) {
        delete data;
        refuse("Select prose to copy.");
        return;
    }
    const auto expected = data->text();
    auto clipboard = QApplication::clipboard();
    clipboard->setMimeData(data);
    if (cut) {
        if (clipboard->mimeData() != data || clipboard->text() != expected) {
            refuse("Clipboard unavailable. Selection kept.");
            return;
        }
        replace({});
    }
}
bool Editor::pasteData(const QMimeData &data) {
    if (!literal && data.hasFormat(mime)) {
        auto obj = QJsonDocument::fromJson(data.data(mime)).object();
        QByteArray source = obj.value("source").toString().toUtf8();
        Projection insert;
        if (obj["v"] == 1 && !source.isEmpty() && insert.parse(source) &&
            sameRegion(insert, 0, insert.cells.size()) && insert.text == data.text() &&
            insert.fragment(source, 0, insert.cells.size()) == source)
            return edit(insert, source, false);
        if (!data.hasText())
            return refuse("Invalid semantic clipboard. No plain text available.");
        emit notice(message = "Invalid semantic clipboard. Pasting literal plain text.");
    }
    if (!data.hasText() || data.text().isEmpty())
        return refuse("Clipboard has no plain text.");
    return replace(data.text());
}
void Editor::insertFromMimeData(const QMimeData *data) {
    if (data)
        pasteData(*data);
}
void Editor::contextMenuEvent(QContextMenuEvent *e) {
    QMenu m;
    m.addAction("Copy", this, [this] { copyVisible(); });
    m.addAction("Cut", this, [this] { copyVisible(true); });
    m.addAction("Paste", this,
                [this] { insertFromMimeData(QApplication::clipboard()->mimeData()); });
    m.exec(e->globalPos());
}
void Editor::mouseReleaseEvent(QMouseEvent *e) {
    if (e->button() != Qt::MiddleButton)
        QTextEdit::mouseReleaseEvent(e);
}
void Editor::keyPressEvent(QKeyEvent *e) {
    if (!buf)
        return;
    if (e->matches(QKeySequence::Undo))
        return history();
    if (e->matches(QKeySequence::Redo))
        return history(true);
    if (e->matches(QKeySequence::Copy))
        return copyVisible();
    if (e->matches(QKeySequence::Cut))
        return copyVisible(true);
    if (e->matches(QKeySequence::Paste)) {
        insertFromMimeData(QApplication::clipboard()->mimeData());
        return;
    }
    const bool ctrl = e->modifiers() & Qt::ControlModifier;
    const auto mode =
        e->modifiers() & Qt::ShiftModifier ? QTextCursor::KeepAnchor : QTextCursor::MoveAnchor;
    auto key = e->key();
    if (ctrl && (key == Qt::Key_Up || key == Qt::Key_Down)) {
        auto c = textCursor();
        c.movePosition(key == Qt::Key_Up ? QTextCursor::PreviousBlock : QTextCursor::NextBlock,
                       mode);
        setTextCursor(c);
        return;
    }
    if (key == Qt::Key_Backspace || key == Qt::Key_Delete) {
        auto c = textCursor();
        bool back = key == Qt::Key_Backspace;
        if (!c.hasSelection()) {
            auto op = ctrl ? (back ? QTextCursor::PreviousWord : QTextCursor::NextWord)
                           : (back ? QTextCursor::PreviousCharacter : QTextCursor::NextCharacter);
            if (!c.movePosition(op, QTextCursor::KeepAnchor))
                return;
            setTextCursor(c);
        }
        replace({});
        return;
    }
    if (key == Qt::Key_Return || key == Qt::Key_Enter) {
        replace("\n");
        return;
    }
    if (!e->text().isEmpty() && (!ctrl || e->modifiers() & Qt::AltModifier) &&
        (e->text().front().unicode() >= 32 || e->text() == "\t")) {
        replace(e->text(), true);
        return;
    }
    if (e->matches(QKeySequence::SelectAll) || key == Qt::Key_Left || key == Qt::Key_Right ||
        key == Qt::Key_Up || key == Qt::Key_Down || key == Qt::Key_PageUp ||
        key == Qt::Key_PageDown || key == Qt::Key_Home || key == Qt::Key_End)
        QTextEdit::keyPressEvent(e);
}
void Editor::inputMethodEvent(QInputMethodEvent *e) {
    if (!buf)
        return;
    if (!e->commitString().isEmpty() || e->replacementLength()) {
        QInputMethodEvent clear;
        QTextEdit::inputMethodEvent(&clear);
        if (e->replacementLength() || e->replacementStart()) {
            int a = textCursor().position() + e->replacementStart(), b = a + e->replacementLength();
            if (!safeSelection(a, b))
                return;
            select(a, b);
        }
        if (!replace(e->commitString()))
            return;
    }
    if (!e->preeditString().isEmpty() || e->commitString().isEmpty()) {
        if (textCursor().hasSelection() && !e->preeditString().isEmpty()) {
            refuse("Finish the selection before composing.");
            return;
        }
        QInputMethodEvent preedit(e->preeditString(), e->attributes());
        QTextEdit::inputMethodEvent(&preedit);
    }
    e->accept();
}
} // namespace probe
