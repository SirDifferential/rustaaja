#include "app/find.h"
#include "app/browser.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFutureWatcher>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QShortcut>
#include <QVBoxLayout>
#include <QtConcurrentRun>

namespace rustaaja {
class ResultList final : public QAbstractListModel {
  public:
    using QAbstractListModel::QAbstractListModel;
    Search search;
    void set(Search result) {
        beginResetModel();
        search = std::move(result);
        endResetModel();
    }
    int rowCount(const QModelIndex &parent = {}) const override {
        return parent.isValid() ? 0 : search.hits.size();
    }
    QVariant data(const QModelIndex &index, int role) const override {
        if (!index.isValid() || index.row() >= rowCount() ||
            (role != Qt::DisplayRole && role != Qt::ToolTipRole))
            return {};
        const auto &hit = search.hits[index.row()];
        const auto &file = search.files[hit.file];
        if (role == Qt::ToolTipRole)
            return file.path.toHtmlEscaped();
        if (hit.start < 0)
            return "Skipped · " + file.path + " · " + file.skipped;
        int start = qMax(0, hit.start - 24);
        if (file.visible[start].isLowSurrogate())
            --start;
        auto sample = file.visible.mid(start, 96);
        if (sample.back().isHighSurrogate())
            sample.chop(1);
        return file.path + " · " + QString::number(hit.line) + "   " + sample.simplified();
    }
};
namespace {
struct Plan {
    QList<Replacement> changes;
    QString error;
};
} // namespace
FindDialog::FindDialog(Browser &owner, QWidget *parent) : QDialog(parent), browser(owner) {
    setObjectName("findDialog");
    resize(680, 440);
    auto layout = new QVBoxLayout(this);
    auto line = new QHBoxLayout;
    term = new QLineEdit;
    term->setObjectName("findText");
    term->setPlaceholderText("Find literal text");
    term->setAccessibleName("Find");
    next = new QPushButton("Next");
    prev = new QPushButton("Previous");
    line->addWidget(term, 1);
    line->addWidget(prev);
    line->addWidget(next);
    layout->addLayout(line);
    replaceRow = new QWidget;
    auto row = new QHBoxLayout(replaceRow);
    row->setContentsMargins(0, 0, 0, 0);
    replacement = new QLineEdit;
    replacement->setObjectName("replaceText");
    replacement->setPlaceholderText("Replace with");
    replacement->setAccessibleName("Replace with");
    one = new QPushButton("Replace");
    all = new QPushButton;
    one->setObjectName("replaceOne");
    all->setObjectName("replaceAll");
    row->addWidget(replacement, 1);
    row->addWidget(one);
    row->addWidget(all);
    layout->addWidget(replaceRow);
    undoProject = new QPushButton("Undo project replacement");
    undoProject->setObjectName("undoProjectReplacement");
    undoProject->setAutoDefault(false);
    undoProject->setToolTip("Available until the next edit, undo or redo in any document.");
    layout->addWidget(undoProject, 0, Qt::AlignRight);
    connect(browser.preview->source, &RawEdit::edited, this, [this] {
        undoProject->setEnabled(!browser.locked && browser.documents.canUndoReplacement());
    });
    connect(undoProject, &QPushButton::clicked, this, [this] {
        if (browser.locked)
            return;
        auto editor = browser.preview->source;
        editor->remember();
        auto error = browser.documents.undoReplacement();
        if (error.isEmpty()) {
            if (!editor->filename().isEmpty())
                editor->bind(&browser.documents, editor->filename(), editor->isReadOnly());
            emit editor->edited();
        }
        reset();
        status->setText(error.isEmpty() ? "Project replacement undone." : error);
    });
    auto options = new QHBoxLayout;
    scope = new QComboBox;
    scope->setAccessibleName("Search scope");
    scope->setObjectName("searchScope");
    scope->addItems({"Current document", "Entire project"});
    sensitive = new QCheckBox("Match case");
    whole = new QCheckBox("Whole words");
    otherFiles = new QCheckBox("Other files");
    extras = new QCheckBox("Unregistered .txt");
    options->addWidget(scope);
    for (auto box : {sensitive, whole, otherFiles, extras}) {
        options->addWidget(box);
        connect(box, &QCheckBox::toggled, this, &FindDialog::reset);
    }
    layout->addLayout(options);
    status = new QLabel;
    status->setTextFormat(Qt::PlainText);
    status->setWordWrap(true);
    status->setObjectName("searchStatus");
    layout->addWidget(status);
    list = new QListView;
    list->setAccessibleName("Matches and skipped files");
    list->setUniformItemSizes(true);
    list->setTextElideMode(Qt::ElideMiddle);
    model = new ResultList(this);
    list->setModel(model);
    layout->addWidget(list, 1);
    connect(scope, &QComboBox::currentIndexChanged, this, &FindDialog::reset);
    connect(term, &QLineEdit::textChanged, this, &FindDialog::reset);
    connect(replacement, &QLineEdit::textChanged, this, [this] {
        ++generation;
        busy(false);
    });
    connect(next, &QPushButton::clicked, this, [this] { find(1); });
    connect(prev, &QPushButton::clicked, this, [this] { find(-1); });
    connect(one, &QPushButton::clicked, this, [this] { replace(false); });
    connect(all, &QPushButton::clicked, this, [this] { replace(true); });
    connect(list, &QListView::clicked, this, [this](QModelIndex i) { choose(i.row()); });
    connect(list, &QListView::activated, this, [this](QModelIndex i) { choose(i.row()); });
    for (auto button : {one, all, next, prev})
        button->setAutoDefault(false);
    connect(term, &QLineEdit::returnPressed, this, [this] { find(1); });
    connect(replacement, &QLineEdit::returnPressed, this, [this] { replace(false); });
    new QShortcut(QKeySequence::Find, this, [this] { present(false); });
    new QShortcut(QKeySequence("Ctrl+H"), this, [this] { present(true); });
    new QShortcut(QKeySequence::FindNext, this, [this] { find(1); });
    new QShortcut(QKeySequence::FindPrevious, this, [this] { find(-1); });
    reset();
}
void FindDialog::present(bool replacing) {
    setWindowTitle(replacing ? "Find and replace" : "Find");
    replaceRow->setVisible(replacing);
    undoProject->setVisible(replacing);
    undoProject->setEnabled(next->isEnabled() && !browser.locked &&
                            browser.documents.canUndoReplacement());
    auto editor = browser.preview->source;
    auto value = editor->textCursor().selectedText();
    if (!value.isEmpty() && !value.contains(QChar::ParagraphSeparator) &&
        !value.contains(QChar::ObjectReplacementCharacter) && value.size() <= term->maxLength() &&
        !isVisible())
        term->setText(value);
    if (editor->filename().isEmpty())
        scope->setCurrentIndex(1);
    if (!isVisible())
        reset();
    show();
    raise();
    activateWindow();
    term->setFocus();
    term->selectAll();
}
void FindDialog::hideEvent(QHideEvent *event) {
    reset();
    QDialog::hideEvent(event);
}
void FindDialog::busy(bool value) {
    undoProject->setEnabled(!value && !browser.locked && browser.documents.canUndoReplacement());
    next->setEnabled(!value);
    prev->setEnabled(!value);
    list->setEnabled(!value);
    one->setEnabled(!value && !browser.locked);
    all->setEnabled(!value && !browser.locked);
}
void FindDialog::reset() {
    ++generation;
    model->set({});
    selected = -1;
    busy(false);
    bool project = scope->currentIndex() == 1;
    otherFiles->setVisible(project);
    extras->setVisible(project);
    all->setText(project ? "Preview all…" : "Replace all");
    status->setText(
        project ? "Visible prose in the saved structure, including disabled scenes and dedication."
                : "Search the current view. Raw mode includes markup.");
}
bool FindDialog::compatible() {
    auto &s = model->search;
    if (!s.query.project && !s.files.empty()) {
        auto &file = s.files.first();
        auto editor = browser.preview->source;
        if (file.path != editor->filename() || file.formatted != editor->isFormatted()) {
            reset();
            status->setText("Document or view changed. Search again.");
            return false;
        }
    }
    return true;
}
void FindDialog::find(int direction) {
    if (!next->isEnabled())
        return;
    if (term->text().isEmpty()) {
        term->setFocus();
        status->setText("Enter text to find.");
        return;
    }
    if (!model->search.files.empty() && compatible()) {
        if (!direction)
            replace(true);
        else
            navigate(direction);
        return;
    }
    Query q{term->text(),
            sensitive->isChecked(),
            whole->isChecked(),
            scope->currentIndex() == 1,
            otherFiles->isChecked(),
            extras->isChecked()};
    auto snapshot = browser.snapshot(q);
    auto ticket = ++generation;
    status->setText("Searching…");
    busy(true);
    auto worker = new QFutureWatcher<Search>(this);
    connect(worker, &QFutureWatcherBase::finished, this, [this, worker, ticket, direction] {
        worker->deleteLater();
        if (ticket != generation)
            return;
        busy(false);
        auto result = worker->result();
        if (!result.error.isEmpty()) {
            status->setText(result.error);
            return;
        }
        auto n = result.hits.size() - result.skipped;
        status->setText(QString("%1 matches · %2 skipped").arg(n).arg(result.skipped));
        model->set(std::move(result));
        if (!n)
            return;
        if (!direction)
            replace(true);
        else
            navigate(direction);
    });
    worker->setFuture(QtConcurrent::run([snapshot = std::move(snapshot)]() mutable {
        snapshot.run();
        return std::move(snapshot);
    }));
}
void FindDialog::navigate(int direction) {
    auto &s = model->search;
    auto count = int(s.hits.size());
    if (count == s.skipped) {
        reset();
        find(direction);
        return;
    }
    int row = selected;
    if (row < 0) {
        auto e = browser.preview->source;
        auto cursor = e->textCursor();
        row = direction > 0 ? -1 : count;
        for (int i = 0; i < count; ++i) {
            auto hit = s.hits[i];
            auto &f = s.files[hit.file];
            if (f.path != e->filename() || f.formatted != e->isFormatted())
                continue;
            if (direction > 0 && hit.start < cursor.selectionEnd())
                row = i;
            if (direction < 0 && hit.end > cursor.selectionStart()) {
                row = i;
                break;
            }
        }
    }
    do {
        row = (row + direction + count) % count;
    } while (s.hits[row].start < 0);
    choose(row);
}
void FindDialog::choose(int row) {
    if (!compatible() || row < 0 || row >= model->rowCount())
        return;
    const auto &s = model->search;
    auto hit = s.hits[row];
    auto &file = s.files[hit.file];
    auto error = s.check(browser.projectFiles(), browser.documents, hit.file);
    if (!error.isEmpty()) {
        reset();
        status->setText(error);
        return;
    }
    auto e = browser.preview->source;
    bool opened = file.path == e->filename() || browser.reveal(file.path);
    if (!opened || hit.start < 0) {
        selected = -1;
        if (opened && e->isFormatted())
            e->revealMode(false);
        status->setText("Skipped · " + file.path + " · " + file.skipped);
        return;
    }
    if (e->isFormatted() != file.formatted && !e->revealMode(file.formatted)) {
        reset();
        status->setText("Cannot open this view. Search again.");
        return;
    }
    if (!browser.documents.find(file.path) ||
        browser.documents.find(file.path)->bytes != file.bytes) {
        reset();
        status->setText("Source changed. Search again.");
        return;
    }
    auto c = e->textCursor();
    c.setPosition(hit.start);
    c.setPosition(hit.end, QTextCursor::KeepAnchor);
    e->setTextCursor(c);
    e->ensureCursorVisible();
    selected = row;
    list->setCurrentIndex(model->index(row));
    list->scrollTo(model->index(row));
    status->setText(QString("%1 matches · %2 skipped · %3 · line %4")
                        .arg(s.hits.size() - s.skipped)
                        .arg(s.skipped)
                        .arg(file.path)
                        .arg(hit.line));
    term->setFocus();
}
void FindDialog::replace(bool every) {
    if (browser.locked || !all->isEnabled() || !compatible())
        return;
    if (model->search.files.empty() || model->rowCount() == model->search.skipped) {
        reset();
        find(every ? 0 : 1);
        return;
    }
    int row = every ? -1 : selected;
    if (!every && row < 0) {
        find(1);
        return;
    }
    const auto &s = model->search;
    if (!s.query.project && browser.preview->source->isReadOnly()) {
        status->setText("This document is read only.");
        return;
    }
    auto ticket = ++generation;
    busy(true);
    status->setText("Checking replacements…");
    auto worker = new QFutureWatcher<Plan>(this);
    connect(worker, &QFutureWatcherBase::finished, this, [this, worker, ticket, row] {
        worker->deleteLater();
        if (ticket != generation)
            return;
        auto plan = worker->result();
        busy(false);
        if (!plan.error.isEmpty()) {
            status->setText(plan.error);
            return;
        }
        if (plan.changes.empty()) {
            status->setText("No changes.");
            return;
        }
        finish(plan.changes, row);
    });
    worker->setFuture(QtConcurrent::run([s, row, value = replacement->text()] {
        Plan plan;
        plan.changes = s.plan(value, row, plan.error);
        return plan;
    }));
}
bool FindDialog::confirm(const QList<Replacement> &changes) {
    auto &s = model->search;
    QDialog dialog(this);
    dialog.setWindowTitle("Preview replacements");
    dialog.resize(540, 370);
    auto layout = new QVBoxLayout(&dialog);
    QStringList lines;
    int total = 0;
    for (auto &c : changes) {
        total += c.count;
        lines << QString::number(c.count) + "   " + s.files[c.file].path;
    }
    for (auto &file : s.files)
        if (!file.skipped.isEmpty())
            lines << "Skipped · " + file.path + " · " + file.skipped;
    auto summary = new QLabel;
    summary->setTextFormat(Qt::PlainText);
    summary->setWordWrap(true);
    summary->setText(QString("Replace %1 matches in %2 files?\n").arg(total).arg(changes.size()) +
                     "Find “" + term->text() + "”\nReplace with “" + replacement->text() +
                     "”\nChanges use normal autosave. You can undo this batch until the next edit, "
                     "undo or redo in any document.");
    layout->addWidget(summary);
    auto preview = new QPlainTextEdit;
    preview->setReadOnly(true);
    preview->setPlainText(lines.join("\n"));
    layout->addWidget(preview);
    auto buttons = new QDialogButtonBox(QDialogButtonBox::Cancel);
    auto accept = buttons->addButton("Replace all", QDialogButtonBox::AcceptRole);
    accept->setObjectName("confirmReplacement");
    buttons->button(QDialogButtonBox::Cancel)->setDefault(true);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    return dialog.exec() == QDialog::Accepted;
}
void FindDialog::finish(const QList<Replacement> &changes, int row) {
    if (!compatible())
        return;
    auto &s = model->search;
    auto ticket = generation;
    if (row < 0 && s.query.project && !confirm(changes)) {
        status->setText("Replacement cancelled.");
        return;
    }
    if (ticket != generation || browser.locked || !compatible())
        return;
    auto e = browser.preview->source;
    if (row >= 0) {
        auto hit = s.hits[row];
        if (e->filename() != s.files[hit.file].path ||
            e->isFormatted() != s.files[hit.file].formatted ||
            e->textCursor().selectionStart() != hit.start ||
            e->textCursor().selectionEnd() != hit.end) {
            reset();
            status->setText("Selection changed. Search again.");
            return;
        }
    }
    e->remember();
    QStringList completed;
    auto error = s.apply(browser.projectFiles(), browser.documents, changes, completed);
    if (row < 0 && s.query.project && error.isEmpty() && !completed.empty())
        browser.documents.rememberReplacement(completed);
    if (!completed.empty()) {
        if (completed.contains(e->filename())) {
            auto name = e->filename();
            e->bind(&browser.documents, name, e->isReadOnly());
            if (row >= 0) {
                auto c = e->textCursor();
                c.setPosition(qMin<int>(s.hits[row].start + replacement->text().size(),
                                        e->document()->characterCount() - 1));
                e->setTextCursor(c);
                e->ensureCursorVisible();
            }
        }
        emit e->edited();
    }
    QString message;
    if (!error.isEmpty()) {
        message = error;
        if (!completed.empty()) {
            message += "\nChanged\n" + completed.join("\n") + "\nNot changed";
            for (auto &c : changes)
                if (!completed.contains(s.files[c.file].path))
                    message += "\n" + s.files[c.file].path;
        }
    } else {
        int total = 0;
        for (auto &c : changes)
            total += c.count;
        message = QString("Replaced %1 matches in %2 files · %3 skipped")
                      .arg(total)
                      .arg(completed.size())
                      .arg(s.skipped);
        if (!changes.first().warning.isEmpty())
            message += "\nCheck source · " + changes.first().warning;
        else if (!s.query.project && s.files.first().manuscript && !s.files.first().formatted)
            message += " · Markup parsed";
        else if (!s.query.project && s.files.first().path.endsWith(".toml") &&
                 !s.files.first().path.startsWith("other-files/"))
            message += " · TOML parsed";
    }
    reset();
    status->setText(message);
}
} // namespace rustaaja
