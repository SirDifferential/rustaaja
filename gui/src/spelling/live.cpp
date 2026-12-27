#include "spelling/live.h"
#include "app/rawedit.h"
#include "spelling/dictionary.h"
#include <QCache>
#include <QRegularExpression>
#include <QScrollBar>
#include <QTextBlock>
#include <QtConcurrentRun>

namespace rustaaja {
using Ranges = QList<QPair<int, int>>;
struct Passage {
    QString text;
    int offset;
};
class SpellingWorker {
    Dictionary dictionary;
    QCache<QString, bool> cache{8192};
    bool attempted = false;

  public:
    Ranges check(const QList<Passage> &passages) {
        if (!attempted) {
            attempted = true;
            const auto error = dictionary.load(DictionaryFiles::defaultEnglish());
            if (!error.isEmpty())
                qWarning().noquote() << error;
        }
        // Projection markers are U+FFFC. Hyphens and markers separate words.
        // Match alphanumeric tokens whole so numbers never leave stray suffixes.
        static const QRegularExpression token(
            R"([\p{L}\p{N}][\p{L}\p{M}\p{N}]*(?:['’][\p{L}\p{N}][\p{L}\p{M}\p{N}]*)*)");
        Ranges errors;
        static const QRegularExpression number(R"(\p{N})");
        for (const auto &[text, offset] : passages) {
            auto matches = token.globalMatch(text);
            while (matches.hasNext()) {
                const auto m = matches.next();
                if (m.capturedLength() > 100)
                    continue;
                auto word =
                    m.captured().normalized(QString::NormalizationForm_C).replace(u'’', u'\'');
                if (word.contains(number))
                    continue;
                auto known = cache.object(word);
                if (!known) {
                    auto accepted = dictionary.accepts(word);
                    if (!accepted)
                        return {};
                    known = new bool(*accepted);
                    cache.insert(word, known);
                }
                if (!*known)
                    errors.append({offset + int(m.capturedStart()), offset + int(m.capturedEnd())});
            }
        }
        return errors;
    }
};

LiveSpelling::LiveSpelling(RawEdit &edit)
    : QObject(&edit), editor(edit), worker(std::make_shared<SpellingWorker>()) {
    debounce.setSingleShot(true);
    debounce.setInterval(150);
    connect(&debounce, &QTimer::timeout, this, &LiveSpelling::submit);
    connect(&editor, &RawEdit::edited, this, &LiveSpelling::schedule);
    connect(&editor, &RawEdit::zoomChanged, this, &LiveSpelling::schedule);
    for (auto bar : {editor.verticalScrollBar(), editor.horizontalScrollBar()}) {
        connect(bar, &QScrollBar::valueChanged, this, &LiveSpelling::schedule);
        connect(bar, &QScrollBar::rangeChanged, this, &LiveSpelling::schedule);
    }
    connect(&watcher, &QFutureWatcher<Ranges>::finished, this, [this] {
        busy = false;
        if (submitted == revision && enabled())
            apply();
        if (pending)
            submit();
    });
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
    composing = false;
    typingAt = -1;
    editor.setExtraSelections({});
    schedule();
}

void LiveSpelling::reloadDictionary() {
    worker = std::make_shared<SpellingWorker>();
    reset();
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
    if (typingAt >= 0) {
        typingAt = -1;
        schedule();
    }
}

void LiveSpelling::composition(bool active) {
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
    QList<QTextEdit::ExtraSelection> decorations;
    for (auto [start, end] : watcher.result()) {
        if (start < typingAt && typingAt <= end)
            continue;
        QTextEdit::ExtraSelection mark;
        mark.cursor = QTextCursor(editor.document());
        mark.cursor.setPosition(start);
        mark.cursor.setPosition(end, QTextCursor::KeepAnchor);
        mark.format.setUnderlineStyle(QTextCharFormat::WaveUnderline);
        mark.format.setUnderlineColor(QColor("#ef4444"));
        decorations.append(mark);
    }
    editor.setExtraSelections(decorations);
}
} // namespace rustaaja
