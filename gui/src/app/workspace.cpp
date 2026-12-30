#include "app/browser.h"
#include "app/build.h"
#include "app/find.h"
#include "app/window.h"
#include "app/wordcount.h"
#include <QApplication>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QInputMethod>
#include <QLabel>
#include <QMenuBar>
#include <QMessageBox>
#include <QPushButton>
#include <QScopedValueRollback>
#include <QStatusBar>
#include <QTextBlock>
#include <algorithm>

namespace rustaaja {
namespace {
Decision conflict(QWidget *owner, const QString &path, bool missing) {
    QMessageBox box(QMessageBox::Warning, "External change", "", QMessageBox::Cancel, owner);
    box.setTextFormat(Qt::PlainText);
    box.setText(path + (missing ? " was deleted or moved." : " changed on disk.") +
                "\n\nCancel keeps your unsaved edits. Saving again will ask before replacing the "
                "disk version.");
    auto keep =
        box.addButton(missing ? "Recreate file" : "Overwrite file", QMessageBox::DestructiveRole);
    auto discard =
        box.addButton(missing ? "Discard edits" : "Reload from disk", QMessageBox::DestructiveRole);
    box.setDefaultButton(QMessageBox::Cancel);
    box.exec();
    if (box.clickedButton() == keep)
        return Decision::Overwrite;
    if (box.clickedButton() == discard)
        return Decision::Discard;
    return Decision::Cancel;
}
} // namespace
void Window::setupEditor(QMenu *file) {
    manuscript = new QLabel;
    manuscript->setObjectName("manuscriptWords");
    manuscript->setToolTip(
        "All text scenes under Manuscript, including disabled and unregistered files.");
    counts = new QLabel;
    counts->setObjectName("documentWords");
    counts->setAlignment(Qt::AlignCenter);
    counts->setToolTip("Today's net change since local midnight includes disabled scenes, back "
                       "matter and dedication. Invalid markup keeps the last known change.");
    auto right = new QWidget;
    auto layout = new QHBoxLayout(right);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(14);
    layout->addStretch();
    positionLabel = new QLabel;
    positionLabel->setObjectName("cursorPosition");
    positionLabel->setToolTip("Source line, editor column [total source lines] · progress by line");
    layout->addWidget(positionLabel);
    timeLabel = new QLabel;
    layout->addWidget(timeLabel);
    timeLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    statusBar()->addWidget(manuscript, 1);
    statusBar()->addWidget(counts);
    statusBar()->addPermanentWidget(right, 1);
    saveAction = file->addAction("&Save all", QKeySequence::Save, this, [this] { sync(true); });
    saveAction->setEnabled(false);
    editMenu = menuBar()->addMenu("&Edit");
    editMenu->setEnabled(false);
    auto editor = [this] { return browser->preview->source; };
    auto undo = editMenu->addAction("&Undo", QKeySequence::Undo, this,
                                    [editor] { editor()->history(false); });
    auto redo = editMenu->addAction("&Redo", QKeySequence::Redo, this,
                                    [editor] { editor()->history(true); });
    editMenu->addSeparator();
    auto cut = editMenu->addAction("Cu&t", QKeySequence::Cut, this, [editor] { editor()->cut(); });
    auto copy =
        editMenu->addAction("&Copy", QKeySequence::Copy, this, [editor] { editor()->copy(); });
    auto paste =
        editMenu->addAction("&Paste", QKeySequence::Paste, this, [editor] { editor()->paste(); });
    editMenu->addAction("Select &all", QKeySequence::SelectAll, this,
                        [editor] { editor()->selectAll(); });
    editMenu->addSeparator();
    editMenu->addAction("&Go to line…", QKeySequence("Ctrl+G"), this, [this, editor] {
        auto e = editor();
        bool ok = false;
        int line = QInputDialog::getInt(this, "Go to line", "Source line", e->sourceLine(), 1,
                                        e->lineCount(), 1, &ok);
        if (ok)
            e->goTo(line);
    });
    connect(editMenu, &QMenu::aboutToShow, this, [=, this] {
        auto e = editor();
        auto b = browser->documents.find(e->filename());
        undo->setEnabled(!e->isReadOnly() && b && !b->undo.empty());
        redo->setEnabled(!e->isReadOnly() && b && !b->redo.empty());
        cut->setEnabled(!e->isReadOnly() && e->textCursor().hasSelection());
        copy->setEnabled(e->textCursor().hasSelection());
        paste->setEnabled(!e->isReadOnly() && e->canPaste());
    });
    connect(editMenu, &QMenu::aboutToHide, this, [=] {
        for (auto a : {undo, redo, cut, copy, paste})
            a->setEnabled(true);
    });
}
void Window::configureEditor() {
    browser->documents.limits(settings.undo, qint64(settings.budget) * 1024 * 1024);
    autosave.start(settings.autosave * 1000);
}
void Window::startEditor() {
    auto find = new FindDialog(*browser, this);
    editMenu->addSeparator();
    editMenu->addAction("&Find…", QKeySequence::Find, this, [find] { find->present(false); });
    editMenu->addAction("&Replace…", QKeySequence("Ctrl+H"), this, [find] { find->present(true); });
    auto editor = browser->preview->source;
    auto updatePosition = [this, editor] {
        if (editor->filename().isEmpty()) {
            positionLabel->clear();
            return;
        }
        const auto cursor = editor->textCursor();
        const auto text = cursor.block().text();
        const auto prefix = QStringView(text).left(cursor.positionInBlock());
        const auto column =
            1 + prefix.size() -
            std::count_if(prefix.begin(), prefix.end(), [](QChar c) { return c.isLowSurrogate(); });
        const int line = editor->sourceLine();
        const int total = editor->lineCount();
        positionLabel->setText(
            QString("%1,%2 [%3] %4%").arg(line).arg(column).arg(total).arg(100LL * line / total));
    };
    connect(editor, &QTextEdit::cursorPositionChanged, this, updatePosition);
    connect(editor, &QTextEdit::textChanged, this, updatePosition);
    connect(editor, &RawEdit::modeChanged, this, updatePosition);
    updatePosition();
    editMenu->setEnabled(true);
    browser->onManuscriptCount = [this](QString text) { manuscript->setText(text); };
    debounce.setSingleShot(true);
    recount.setSingleShot(true);
    auto changed = [this] {
        auto dirty = !browser->documents.dirty().isEmpty();
        setDirty(dirty);
        saveAction->setEnabled(dirty);
        recount.start(120);
    };
    connect(editor, &RawEdit::saveRequested, saveAction, &QAction::trigger);
    connect(editor, &RawEdit::zoomChanged, this, [this](int pointSize) {
        const auto before = settings;
        settings.zoomSteps = pointSize - settings.size;
        if (!settings.saveChanges(before))
            notice("Could not save editor zoom.");
    });
    connect(editor, &RawEdit::edited, this, changed);
    connect(editor, &RawEdit::refused, this, &Window::notice);
    connect(editor, &QTextEdit::selectionChanged, this, [this] { recount.start(120); });
    connect(editor, &QTextEdit::textChanged, this, [this] { recount.start(120); });
    connect(&recount, &QTimer::timeout, this, &Window::updateCounts);
    connect(&watcher, &QFileSystemWatcher::directoryChanged, this, [this] { debounce.start(180); });
    connect(&watcher, &QFileSystemWatcher::fileChanged, this, [this] { debounce.start(180); });
    connect(&debounce, &QTimer::timeout, this, [this] { sync(false); });
    connect(&poll, &QTimer::timeout, this, [this] {
        if (!syncing && browser->diskChanged())
            sync(false);
    });
    connect(&autosave, &QTimer::timeout, this, [this] {
        if (!browser->documents.dirty().isEmpty())
            sync(true);
    });
    connect(&checkpoint, &QTimer::timeout, this, &Window::saveTime);
    connect(&ticker, &QTimer::timeout, this, [this] {
        updateTime();
        if (browser->documents.rollDay())
            updateCounts();
    });
    configureEditor();
    poll.start(4000);
    checkpoint.start(120000);
    ticker.start(10000);
    watch();
    updateCounts();
    updateTime();
    if (!browser->clock.error().isEmpty())
        notice(browser->clock.error());
}
void Window::watch() {
    auto old = watcher.files() + watcher.directories();
    if (!old.isEmpty())
        watcher.removePaths(old);
    auto paths = browser->watchPaths();
    if (!paths.isEmpty())
        watcher.addPaths(paths);
}
void Window::updateCounts() {
    auto e = browser->preview->source;
    auto b = browser->documents.find(e->filename());
    QString text;
    if (b) {
        auto n = b->count();
        if (n < 0)
            text = "Words unavailable";
        else if (e->textCursor().hasSelection())
            text = QString("%1 of %2 words selected")
                       .arg(formatWordCount(e->selectedWords()), formatWordCount(n));
        else
            text = QString(n == 1 ? "%1 word" : "%1 words").arg(formatWordCount(n));
        text = (e->isReadOnly()    ? "Read only · "
                : e->isFormatted() ? "Formatted · "
                                   : "Raw · ") +
               text + "   ·   ";
        browser->updateSizes();
    }
    browser->updateSelectionCount();
    auto delta = browser->documents.todayWords();
    auto pending = browser->documents.uncertain() || !browser->clock.error().isEmpty();
    counts->setText(text + QString(qAbs(delta) == 1 ? "%1%2%3 word today" : "%1%2%3 words today")
                               .arg(pending ? "≈ " : "", delta > 0 ? "+" : "")
                               .arg(formatWordCount(delta)));
}
void Window::updateTime() {
    if (browser->locked) {
        timeLabel->setText("Read only");
        return;
    }
    if (!timeError.isEmpty()) {
        timeLabel->setText("Stats unsaved");
        timeLabel->setToolTip(timeError);
        return;
    }
    auto total = browser->clock.total();
    timeLabel->setText(
        browser->clock.error().isEmpty()
            ? QString("Open %1 h %2 min").arg(total / 3600000).arg(total / 60000 % 60)
            : "Project time unavailable");
    timeLabel->setToolTip(
        browser->clock.error().isEmpty()
            ? QString("%1 days · %2 ms total, including idle time").arg(total / 86400000).arg(total)
            : browser->clock.error());
}
void Window::saveTime() {
    if (browser->locked)
        return;
    if (browser->documents.rollDay())
        updateCounts();
    timeError = browser->clock.checkpoint(browser->documents.committedWords());
    if (!timeError.isEmpty())
        notice("Project statistics could not be saved. " + timeError);
    updateTime();
}
bool Window::sync(bool saving, bool closing) {
    if (!browser || syncing || compiling)
        return false;
    QScopedValueRollback guard(syncing, true);
    auto editor = browser->preview->source;
    if (QApplication::focusWidget() == editor)
        QGuiApplication::inputMethod()->commit();
    editor->remember();
    auto changed = browser->diskChanged();
    if (changed)
        browser->reload();
    Report report;
    if (browser->locked && !browser->documents.dirty().isEmpty()) {
        report.errors << "Unsupported schema. Restore the original schema before saving.";
    } else {
        report = browser->documents.sync(saving, [this](const QString &path, const Source &disk) {
            return conflict(this, path, disk.missing);
        });
    }
    if (!report.saved.isEmpty() || !report.reloaded.isEmpty())
        browser->reload();
    if (changed || !report.saved.isEmpty() || !report.reloaded.isEmpty()) {
        watch();
        if (!closing && client && !(buildDialog && buildDialog->isVisible())) {
            if (client->busy()) {
                recheck = true;
                client->invalidate();
            } else
                run(false);
        }
    }
    bool dirty = !browser->documents.dirty().isEmpty();
    setDirty(dirty);
    saveAction->setEnabled(dirty);
    updateCounts();
    if (report.ok())
        return !saving || !dirty;
    QString text = report.errors.join("\n");
    if (report.cancelled)
        text += "\nUnresolved changes were kept in the editor.";
    if (!report.saved.isEmpty())
        text += "\n\nSaved files\n" + report.saved.join("\n");
    if (!saving && !closing) {
        notice(text.trimmed());
        return false;
    }
    if (!closing && report.errors.isEmpty()) {
        notice(text.trimmed());
        return false;
    }
    QMessageBox box(QMessageBox::Warning, "Unsaved changes", "", QMessageBox::Cancel, this);
    box.setTextFormat(Qt::PlainText);
    box.setText(text.trimmed());
    box.setDefaultButton(QMessageBox::Cancel);
    QPushButton *discard = nullptr;
    if (closing) {
        box.setInformativeText("Closing anyway discards all remaining unsaved changes.");
        discard = box.addButton("Close anyway", QMessageBox::DestructiveRole);
    }
    box.exec();
    return discard && box.clickedButton() == discard;
}
} // namespace rustaaja
