#include "app/rawedit.h"
#include "spelling/live.h"
#include <QAbstractTextDocumentLayout>
#include <QContextMenuEvent>
#include <QKeyEvent>
#include <QMenu>
#include <QMimeData>
#include <QRegularExpression>
#include <QScopedValueRollback>
#include <QScrollBar>
#include <QSyntaxHighlighter>
#include <QTextBlock>
#include <QTextFrame>
#include <QTimer>
#include <QWheelEvent>

namespace rustaaja {
namespace {
class Highlight : public QSyntaxHighlighter {
  public:
    const bool &light;
    Highlight(QTextDocument *document, const bool &light)
        : QSyntaxHighlighter(document), light(light) {}
    void highlightBlock(const QString &line) override {
        static const QRegularExpression token(
            R"(\[/?[A-Za-z][^\]\n]*\]|^\s*[A-Za-z0-9_-]+(?=\s*=)|^\s*#.*$)");
        auto matches = token.globalMatch(line);
        while (matches.hasNext()) {
            auto m = matches.next();
            setFormat(m.capturedStart(), m.capturedLength(), QColor(light ? "#225b86" : "#91bde6"));
        }
    }
};
} // namespace
RawEdit::RawEdit() {
    setAcceptRichText(false);
    setAcceptDrops(false);
    setAutoFormatting(QTextEdit::AutoNone);
    setUndoRedoEnabled(false);
    setReadOnly(true);
    setAccessibleName("Raw source");
    spelling = new LiveSpelling(*this);
    highlight = new Highlight(document(), light);
    document()->documentLayout()->registerHandler(QTextFormat::UserObject + 1, new Marker(this));
    connect(this, &QTextEdit::cursorPositionChanged, this, [this] {
        if (formatted && !replacing) {
            spelling->cursorMoved();
            pending.clear();
            continuation.clear();
            store->separate();
        }
    });
    connect(document(), &QTextDocument::contentsChange, this, &RawEdit::change);
}
void RawEdit::setDisplayText(const QString &text) {
    setPlainText(text);
    // setPlainText resets the root frame. Keep the extra space scrollable in both modes.
    auto frame = document()->rootFrame();
    auto format = frame->frameFormat();
    // The editor already supplies 18 px of padding at both ends.
    const auto margin = document()->documentMargin();
    format.setTopMargin(margin + 72);
    format.setBottomMargin(margin + 162);
    frame->setFrameFormat(format);
}
void RawEdit::remember() {
    if (!store)
        return;
    if (auto b = store->find(path)) {
        auto raw = [&](int pos) {
            if (!formatted || pos > map.cells.size())
                return pos;
            return b->position(map.offset(pos));
        };
        b->cursor = raw(textCursor().position());
        b->anchor = raw(textCursor().anchor());
        b->scroll = verticalScrollBar()->value();
    }
    store->separate();
}
void RawEdit::setPageColor(QColor color) {
    if (page == color)
        return;
    page = color;
    light = page.lightness() >= 128;
    if (formatted) {
        const auto cursor = textCursor();
        showProjection(cursor.anchor(), cursor.position());
    } else
        highlight->rehighlight();
}
void RawEdit::bind(Documents *documents, const QString &name, bool locked) {
    store = documents;
    path = name;
    setReadOnly(locked || !store);
    // A refresh unbinds the editor briefly before restoring the same scene.
    if (store && path != temporaryModePath)
        temporaryModePath.clear();
    render(temporaryModePath.isEmpty() ? preferFormatted : !preferFormatted);
}
void RawEdit::render(bool useFormatted) {
    QScopedValueRollback guard(replacing, true);
    auto b = store ? store->find(path) : nullptr;
    pending.clear();
    continuation.clear();
    formatted = false;
    spelling->reset();
    map = {};
    if (!b) {
        emit modeChanged({});
        clear();
        return;
    }
    QString error;
    if (b->manuscript && useFormatted) {
        if (map.parse(b->bytes, b->registry)) {
            formatted = true;
            b->current = words(map.prose());
            generation = b->revision;
            highlight->setDocument(nullptr);
            auto display = [&](int p) { return map.position(qMax(0, b->offset(p))); };
            showProjection(display(b->anchor), display(b->cursor));
            verticalScrollBar()->setValue(b->scroll);
            setAccessibleName("Formatted prose");
            emit modeChanged({});
            return;
        }
        error = map.error;
        b->current = -1;
        map = {};
    } else if (b->manuscript) {
        Projection check;
        if (!check.parse(b->bytes, b->registry))
            error = check.error;
    }
    emit modeChanged(error);
    setAccessibleName("Raw source");
    highlight->setDocument(document());
    setDisplayText(b->display());
    auto cursor = textCursor();
    auto safe = [&](int pos) {
        pos = qBound(0, pos, document()->characterCount() - 1);
        if (document()->characterAt(pos).isLowSurrogate())
            --pos;
        return pos;
    };
    cursor.setPosition(safe(b->anchor));
    cursor.setPosition(safe(b->cursor), QTextCursor::KeepAnchor);
    setTextCursor(cursor);
    verticalScrollBar()->setValue(b->scroll);
}
void RawEdit::change(int pos, int removed, int added) {
    if (replacing || !store || isReadOnly())
        return;
    auto b = store->find(path);
    if (!b)
        return;
    if (formatted) {
        if (added || removed)
            QTimer::singleShot(0, this, [this] {
                if (formatted &&
                    document()->toRawText().replace(QChar::ParagraphSeparator, '\n') != map.text) {
                    render(formatted);
                    refuse("Use a semantic command to edit this range.");
                }
            });
        return;
    }
    auto old = b->display();
    int end = document()->characterCount() - 1;
    auto c = QTextCursor(document());
    if (pos < 0 || pos > end || pos > old.size())
        return;
    c.setPosition(pos);
    c.setPosition(qMin(end, pos + added), QTextCursor::KeepAnchor);
    auto insert = c.selectedText().replace(QChar::ParagraphSeparator, '\n');
    int count = qMin<qsizetype>(removed, old.size() - pos);
    auto before = QStringView(old).mid(pos, count);
    if (before == insert)
        return;
    // Qt can report an entire re-formatted block. Preserve untouched line endings.
    while (count && !insert.isEmpty() && before.back() == insert.back() &&
           !insert.back().isLowSurrogate()) {
        --count;
        before.chop(1);
        insert.chop(1);
    }
    if (!store->edit(path, pos, count, insert, typing)) {
        QTimer::singleShot(0, this, [this] {
            render(formatted);
            emit refused(
                "Cannot insert this text. Check UTF-8, control characters and the 8 MiB limit.");
        });
        return;
    }
    emit edited();
}
void RawEdit::history(bool redo) {
    if (!store || isReadOnly())
        return;
    remember();
    if (store->undo(path, redo)) {
        render(formatted);
        ensureCursorVisible();
        emit edited();
    }
}
void RawEdit::justify(bool enabled) {
    auto option = document()->defaultTextOption();
    option.setAlignment(enabled ? Qt::AlignJustify : Qt::AlignLeft);
    document()->setDefaultTextOption(option);
}
bool RawEdit::selectSourceRange(qint64 start, qint64 end) {
    auto b = buffer();
    auto valid = [b](qint64 pos) {
        return pos >= 0 && pos <= b->bytes.size() &&
               (pos == b->bytes.size() || (b->bytes[pos] & 0xc0) != 0x80);
    };
    if (!b || start > end || !valid(start) || !valid(end))
        return false;
    int from = b->position(start), to = b->position(end);
    if (formatted) {
        auto first = map.position(start), last = map.position(end);
        if (first < last && map.cells[first].lo == start && map.cells[last - 1].hi == end) {
            from = first;
            to = last;
        } else if (!revealMode(false)) {
            return false;
        }
    }
    select(from, to);
    ensureCursorVisible();
    setFocus();
    return true;
}
void RawEdit::goTo(int line) {
    if (formatted) {
        auto pos = map.location(buffer()->bytes, line);
        select(pos, pos);
        ensureCursorVisible();
        setFocus();
        return;
    }
    auto block = document()->findBlockByNumber(line - 1);
    if (block.isValid()) {
        setTextCursor(QTextCursor(block));
        ensureCursorVisible();
        setFocus();
    }
}
void RawEdit::mousePressEvent(QMouseEvent *e) {
    pending.clear();
    continuation.clear();
    if (store)
        store->separate();
    QTextEdit::mousePressEvent(e);
}
void RawEdit::zoomBy(int steps) {
    auto size = document()->defaultFont().pointSize();
    if (size <= 0 || !steps)
        return;
    QScopedValueRollback guard(replacing, true);
    const int next = qBound(4, size + steps, 144);
    if (next != size) {
        zoomIn(next - size);
        emit zoomChanged(next);
    }
}
void RawEdit::resizeEvent(QResizeEvent *event) {
    QTextEdit::resizeEvent(event);
    spelling->schedule();
}
void RawEdit::wheelEvent(QWheelEvent *event) {
    if (!(event->modifiers() & Qt::ControlModifier)) {
        wheelDelta = 0;
        return QTextEdit::wheelEvent(event);
    }
    wheelDelta += event->angleDelta().y();
    zoomBy(wheelDelta / 120);
    wheelDelta %= 120;
    event->accept();
}
void RawEdit::keyPressEvent(QKeyEvent *e) {
    auto mods = e->modifiers();
    if (mods.testFlag(Qt::ControlModifier) && !(mods & (Qt::AltModifier | Qt::MetaModifier))) {
        if (e->key() == Qt::Key_Plus || e->key() == Qt::Key_Equal)
            return zoomBy(1);
        if (e->key() == Qt::Key_Minus)
            return zoomBy(-1);
    }
    if (e->matches(QKeySequence::Save)) {
        emit saveRequested();
        return;
    }
    if (e->matches(QKeySequence::Undo))
        return history(false);
    if (e->matches(QKeySequence::Redo))
        return history(true);
    if (formatted)
        return semanticKey(e);
    bool ctrl = e->modifiers() & Qt::ControlModifier;
    QScopedValueRollback guard(typing,
                               !ctrl && !e->text().isEmpty() && e->text().front().unicode() >= 32);
    if (!typing && store)
        store->separate();
    if (ctrl && (e->key() == Qt::Key_Up || e->key() == Qt::Key_Down)) {
        auto c = textCursor();
        c.movePosition(e->key() == Qt::Key_Up ? QTextCursor::PreviousBlock : QTextCursor::NextBlock,
                       e->modifiers() & Qt::ShiftModifier ? QTextCursor::KeepAnchor
                                                          : QTextCursor::MoveAnchor);
        setTextCursor(c);
        return;
    }
    if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) {
        if (!isReadOnly())
            insertPlainText("\n");
        return;
    }
    QTextEdit::keyPressEvent(e);
}
bool RawEdit::canInsertFromMimeData(const QMimeData *mime) const { return mime && mime->hasText(); }
void RawEdit::insertFromMimeData(const QMimeData *mime) {
    if (!store || isReadOnly() || !canInsertFromMimeData(mime))
        return;
    if (formatted) {
        pasteData(*mime);
        return;
    }
    auto c = textCursor();
    auto text = mime->text();
    auto begin = c.selectionStart();
    if (!store->edit(path, begin, c.selectionEnd() - begin, text)) {
        emit refused("Paste rejected. Check control characters and the 8 MiB limit.");
        return;
    }
    remember();
    auto b = store->find(path);
    b->cursor = b->anchor = begin + text.replace("\r\n", "\n").size();
    render(formatted);
    ensureCursorVisible();
    emit edited();
}
QMimeData *RawEdit::createMimeDataFromSelection() const {
    if (formatted)
        return semanticCopy();
    auto data = new QMimeData;
    auto c = textCursor();
    if (auto b = store ? store->find(path) : nullptr) {
        auto start = b->offset(c.selectionStart()), end = b->offset(c.selectionEnd());
        if (start >= 0 && end >= start)
            data->setText(decode(b->bytes.mid(start, end - start)));
    } else
        data->setText(c.selectedText().replace(QChar::ParagraphSeparator, '\n'));
    return data;
}
void RawEdit::setSpellingProject(ProjectDictionary *project) { spelling->setProject(project); }
void RawEdit::stepSpelling(bool forward, bool acrossFiles) {
    spelling->cancelStep();
    emit spellingNavigationRequested(forward, acrossFiles);
    if (!acrossFiles)
        spelling->step(forward);
}
void RawEdit::contextMenuEvent(QContextMenuEvent *e) {
    QMenu menu(this);
    spelling->addActions(menu, e->pos());
    auto b = store ? store->find(path) : nullptr;
    menu.addAction("Undo", this, [this] { history(false); })
        ->setEnabled(!isReadOnly() && b && !b->undo.empty());
    menu.addAction("Redo", this, [this] { history(true); })
        ->setEnabled(!isReadOnly() && b && !b->redo.empty());
    menu.addSeparator();
    menu.addAction("Cut", this, &RawEdit::cut)
        ->setEnabled(!isReadOnly() && textCursor().hasSelection());
    menu.addAction("Copy", this, &RawEdit::copy)->setEnabled(textCursor().hasSelection());
    menu.addAction("Paste", this, &QTextEdit::paste)->setEnabled(!isReadOnly() && canPaste());
    menu.addAction("Select all", this, &QTextEdit::selectAll);
    menu.exec(e->globalPos());
}
} // namespace rustaaja
