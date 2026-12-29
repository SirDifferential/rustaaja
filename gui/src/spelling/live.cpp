#include "spelling/live.h"
#include "app/rawedit.h"
#include "spelling/worker.h"
#include <QMenu>
#include <QMessageBox>
#include <QScrollBar>
#include <QTextBlock>
#include <QtConcurrentRun>
#include <algorithm>

namespace rustaaja {
LiveSpelling::LiveSpelling(RawEdit &edit)
    : QObject(&edit), editor(edit), worker(std::make_shared<SpellingWorker>()) {
    debounce.setSingleShot(true);
    debounce.setInterval(150);
    connect(&debounce, &QTimer::timeout, this, &LiveSpelling::submit);
    connect(&editor, &RawEdit::edited, this, [this] {
        ++fileRevision;
        requested = Step::None;
        schedule();
    });
    connect(&editor, &RawEdit::zoomChanged, this, &LiveSpelling::schedule);
    for (auto bar : {editor.verticalScrollBar(), editor.horizontalScrollBar()}) {
        connect(bar, &QScrollBar::valueChanged, this, &LiveSpelling::schedule);
        connect(bar, &QScrollBar::rangeChanged, this, &LiveSpelling::schedule);
    }
    connect(&watcher, &QFutureWatcher<Ranges>::finished, this, [this] {
        if (submitted == revision && enabled())
            apply();
        continueWork();
    });
    connect(&fileWatcher, &QFutureWatcher<Ranges>::finished, this, &LiveSpelling::continueWork);
    connect(&editor, &QTextEdit::selectionChanged, this, [this] { requested = Step::None; });
}

bool LiveSpelling::enabled() const {
    return editor.isFormatted() && editor.filename().endsWith(".txt", Qt::CaseInsensitive);
}

void LiveSpelling::schedule() {
    ++revision;
    pending = false;
    debounce.stop();
    if (enabled() && !composing)
        debounce.start();
}

void LiveSpelling::reset() {
    ++fileRevision;
    requested = Step::None;
    composing = false;
    typingAt = -1;
    editor.setExtraSelections({});
    schedule();
}

void LiveSpelling::setProject(ProjectDictionary *dictionary) {
    if (project)
        disconnect(project, nullptr, this, nullptr);
    project = dictionary;
    if (project)
        connect(project, &ProjectDictionary::changed, this, &LiveSpelling::projectChanged);
    projectChanged(true);
}

void LiveSpelling::projectChanged(bool dictionaryChanged) {
    if (dictionaryChanged) {
        worker = std::make_shared<SpellingWorker>();
        if (project) {
            worker->selection.id = project->options().id;
            worker->selection.custom = project->options().custom;
        }
    } else if (submitted && submitted == revision && !busy && enabled()) {
        // The worker caches system verdicts only. Reapply the project filter immediately.
        apply();
        return;
    }
    reset();
}

void LiveSpelling::addActions(QMenu &menu, QPoint point) {
    if (!project || !enabled())
        return;
    const auto at = editor.cursorForPosition(point).position();
    for (const auto &mark : editor.extraSelections()) {
        const auto cursor = mark.cursor;
        if (at < cursor.selectionStart() || at > cursor.selectionEnd())
            continue;
        // A click in the empty margin also maps to the closest cursor boundary.
        auto start = cursor, end = cursor;
        start.setPosition(cursor.selectionStart());
        end.setPosition(cursor.selectionEnd());
        const auto a = editor.cursorRect(start), b = editor.cursorRect(end);
        if (point.y() < a.top() || point.y() > b.bottom() ||
            (a.top() == b.top() && !a.united(b).contains(point)) ||
            (a.top() != b.top() && ((at == cursor.selectionStart() && point.x() < a.left()) ||
                                    (at == cursor.selectionEnd() && point.x() > b.right()))))
            continue;
        const auto word = cursor.selectedText();
        menu.addAction("Ignore word", this, [this, word] {
            if (project)
                project->ignore(word);
        });
        for (auto kind : {Learn::Word, Learn::Name}) {
            const auto label =
                (kind == Learn::Name ? "Learn name " : "Learn word ") + learnedForm(word, kind);
            auto add = menu.addAction(label, this, [this, word, kind] {
                if (!project)
                    return;
                const auto error = project->learn(word, kind);
                if (!error.isEmpty())
                    QMessageBox::warning(&editor, "Project dictionary", error);
            });
            add->setEnabled(!editor.isReadOnly() && !project->locked);
        }
        menu.addSeparator();
        return;
    }
}

void LiveSpelling::hideCurrent() {
    const auto at = editor.textCursor().position();
    auto decorations = editor.extraSelections();
    if (decorations.removeIf([at](const auto &s) {
            return s.cursor.selectionStart() <= at && at <= s.cursor.selectionEnd();
        }))
        editor.setExtraSelections(decorations);
}

void LiveSpelling::typed() {
    typingAt = editor.textCursor().position();
    hideCurrent();
}

void LiveSpelling::cursorMoved() {
    requested = Step::None;
    if (typingAt >= 0) {
        typingAt = -1;
        schedule();
    }
}

void LiveSpelling::composition(bool active) {
    requested = Step::None;
    composing = active;
    typingAt = -1;
    if (active)
        hideCurrent();
    schedule();
}

// Keep dictionary work independent of Qt rendering and other application jobs.
QThreadPool &LiveSpelling::pool() {
    static QThreadPool threads;
    return threads;
}

// Serialize viewport and file checks so the same Hunspell instance and cache
// serve both. Scrolling invalidates viewport work but keeps the file index.
void LiveSpelling::continueWork() {
    busy = false;
    if (requested != Step::None)
        navigate();
    if (pending && !busy)
        submit();
}

void LiveSpelling::step(bool forward) {
    if (!enabled() || composing || editor.view().text.isEmpty())
        return;
    requested = forward ? Step::Next : Step::Previous;
    if (!busy)
        navigate();
}

void LiveSpelling::navigate() {
    if (scanned != fileRevision) {
        scanned = fileRevision;
        busy = true;
        fileWatcher.setFuture(
            QtConcurrent::run(&pool(), [state = worker, text = editor.view().text] {
                return state->check({{text, 0}});
            }));
        return;
    }

    const bool forward = requested == Step::Next;
    requested = Step::None;
    const auto errors = fileWatcher.result();
    auto cursor = editor.textCursor();
    const auto first = errors.cbegin(), last = errors.cend();
    auto it = std::partition_point(first, last, [&](auto range) {
        return forward ? range.first < cursor.selectionEnd()
                       : range.second <= cursor.selectionStart();
    });
    for (qsizetype remaining = errors.size(); remaining > 0; --remaining) {
        if (forward && it == last)
            it = first;
        if (!forward && it == first)
            it = last;
        const auto [start, end] = forward ? *it++ : *--it;
        if (project && project->accepts(editor.view().text.mid(start, end - start)))
            continue;
        cursorMoved();
        cursor.setPosition(start);
        cursor.setPosition(end, QTextCursor::KeepAnchor);
        editor.setTextCursor(cursor);
        editor.ensureCursorVisible();
        editor.setFocus();
        return;
    }
}

void LiveSpelling::submit() {
    if (busy) {
        pending = true;
        return;
    }
    const auto &text = editor.view().text;
    if (text.isEmpty() || !enabled() || composing)
        return;
    // Limit overscan even when wrapping is disabled or one paragraph spans many screens.
    const auto rect = editor.viewport()->rect();
    const auto top = editor.cursorForPosition(rect.topLeft());
    const auto bottom = editor.cursorForPosition(rect.bottomRight());
    QList<Passage> passages;
    auto first = top.block().previous();
    if (!first.isValid())
        first = top.block();
    for (auto block = first; block.isValid() && block.blockNumber() <= bottom.blockNumber() + 1;
         block = block.next()) {
        const int start = block.position(), end = start + block.length() - 1;
        int from = qMax(start, top.position() - 2048);
        int to = qMin(end, bottom.position() + 2048);
        if (editor.lineWrapMode() == QTextEdit::NoWrap && block.layout()->lineCount()) {
            const auto line = block.layout()->lineAt(0);
            const int x = editor.horizontalScrollBar()->value() - block.layout()->position().x();
            const int left = line.xToCursor(x), right = line.xToCursor(x + rect.width());
            from = qMax(start, start + qMin(left, right) - 128);
            to = qMin(end, start + qMax(left, right) + 128);
        }
        // Never submit half a word at a clipped boundary.
        while (from > start && from < to && !text[from - 1].isSpace())
            ++from;
        while (to < end && to > from && !text[to].isSpace())
            --to;
        if (from < to)
            passages.append({text.mid(from, to - from), from});
    }
    submitted = revision;
    busy = true;
    pending = false;
    watcher.setFuture(QtConcurrent::run(&pool(), [state = worker, passages = std::move(passages)] {
        return state->check(passages);
    }));
}

void LiveSpelling::apply() {
    if (project)
        project->lookupError = worker->error;
    QList<QTextEdit::ExtraSelection> decorations;
    for (auto [start, end] : watcher.result()) {
        if (start < typingAt && typingAt <= end)
            continue;
        QTextEdit::ExtraSelection mark;
        mark.cursor = QTextCursor(editor.document());
        mark.cursor.setPosition(start);
        mark.cursor.setPosition(end, QTextCursor::KeepAnchor);
        if (project && project->accepts(mark.cursor.selectedText()))
            continue;
        mark.format.setUnderlineStyle(QTextCharFormat::WaveUnderline);
        mark.format.setUnderlineColor(QColor("#ef4444"));
        decorations.append(mark);
    }
    editor.setExtraSelections(decorations);
}
} // namespace rustaaja
