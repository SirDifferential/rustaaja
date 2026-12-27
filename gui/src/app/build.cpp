#include "app/build.h"
#include "app/browser.h"
#include "app/window.h"
#include "app/wordcount.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDesktopServices>
#include <QFileDialog>
#include <QFutureWatcher>
#include <QHeaderView>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QSignalBlocker>
#include <QSplitter>
#include <QTabWidget>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QtConcurrentRun>
#include <toml++/toml.hpp>
namespace rustaaja {
namespace {
QLabel *label() {
    auto l = new QLabel;
    l->setTextFormat(Qt::PlainText);
    l->setWordWrap(true);
    return l;
}
QString formatOf(const QByteArray &bytes) {
    try {
        auto t = toml::parse(bytes.toStdString());
        return QString::fromStdString(t["target"].value_or(std::string{}));
    } catch (const toml::parse_error &) {
        return {};
    }
}
QString profilePath(QString name) { return "export-profiles/" + name + ".toml"; }
} // namespace
BuildDialog::BuildDialog(Window &owner) : QDialog(&owner), window(owner), browser(*owner.browser) {
    setWindowTitle("Build and validate");
    setObjectName("buildDialog");
    setWindowModality(Qt::WindowModal);
    resize(940, 620);
    auto layout = new QVBoxLayout(this);
    auto split = new QSplitter;
    layout->addWidget(split, 1);
    options = new QWidget;
    auto left = new QVBoxLayout(options);
    left->setContentsMargins(0, 0, 8, 0);
    split->addWidget(options);
    auto row = new QHBoxLayout;
    left->addLayout(row);
    target = new QComboBox;
    target->setObjectName("target");
    target->setAccessibleName("Format");
    target->addItems({"EPUB", "ODT", "PDF"});
    profile = new QComboBox;
    profile->setObjectName("profile");
    profile->setAccessibleName("Export profile");
    row->addWidget(target);
    row->addWidget(profile, 1);
    strict = new QCheckBox("Strict · warnings stop publication");
    allProfiles = new QCheckBox("Validate all profiles");
    left->addWidget(strict);
    left->addWidget(allProfiles);
    tree = new QTreeWidget;
    tree->setObjectName("buildSelection");
    tree->setHeaderLabels({"Narrative scenes", "Words"});
    tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    tree->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    tree->header()->setStretchLastSection(false);
    left->addWidget(tree, 1);
    partial = new QCheckBox("Partial even when all scenes are selected");
    partial->setObjectName("forcePartial");
    strict->setObjectName("strict");
    allProfiles->setObjectName("allProfiles");
    left->addWidget(partial);
    totals = label();
    totals->setObjectName("buildTotals");
    left->addWidget(totals);
    scope = label();
    left->addWidget(scope);
    auto tabs = new QTabWidget;
    split->addWidget(tabs);
    issues = new QTreeWidget;
    issues->setObjectName("diagnostics");
    issues->setHeaderLabels({"Severity", "Diagnostic"});
    issues->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    issues->setRootIsDecorated(false);
    issues->setWordWrap(true);
    tabs->addTab(issues, "Diagnostics");
    log = new QPlainTextEdit;
    log->setReadOnly(true);
    log->setMaximumBlockCount(3000);
    tabs->addTab(log, "Log");
    split->setSizes({420, 510});
    status = label();
    status->setObjectName("buildStatus");
    layout->addWidget(status);
    auto buttons = new QHBoxLayout;
    layout->addLayout(buttons);
    validate = new QPushButton("Validate");
    build = new QPushButton("Build…");
    stop = new QPushButton("Close");
    retry = new QPushButton("Retry copy…");
    openCopy = new QPushButton("Open saved copy");
    retry->hide();
    openCopy->hide();
    for (auto button : {openCopy, retry, validate, build, stop}) {
        button->setAutoDefault(false);
        buttons->addWidget(button);
    }
    connect(validate, &QPushButton::clicked, this, [this] { submit(false); });
    connect(build, &QPushButton::clicked, this, [this] { submit(true); });
    connect(stop, &QPushButton::clicked, this, &BuildDialog::reject);
    connect(openCopy, &QPushButton::clicked, this, [this] {
        OutputFile saved;
        auto error =
            Delivery::choose(window.root, destination.path, target->currentText().toLower(), saved);
        if (!error.isEmpty() || saved.entry.type != Entry::File)
            return status->setText("The saved copy is no longer available.");
        if (!QDesktopServices::openUrl(QUrl::fromLocalFile(destination.path)))
            status->setText("Could not open " + destination.path);
    });
    connect(retry, &QPushButton::clicked, this, [this] {
        auto file = choose();
        if (file.isEmpty())
            return;
        if (!current || !fresh())
            return invalidate();
        auto error =
            Delivery::choose(window.root, file, target->currentText().toLower(), destination);
        if (!error.isEmpty())
            return status->setText(error);
        freeze(true);
        copy();
    });
    connect(tree, &QTreeWidget::itemChanged, this, [this] { updateSelection(); });
    connect(partial, &QCheckBox::toggled, this, &BuildDialog::updateSelection);
    connect(target, &QComboBox::currentIndexChanged, this, [this] {
        invalidate();
        updateProfiles();
    });
    connect(profile, &QComboBox::currentIndexChanged, this, [this] {
        invalidate();
        updateSelection();
    });
    for (auto flag : {strict, allProfiles})
        connect(flag, &QCheckBox::toggled, this, [this] {
            invalidate();
            updateSelection();
        });
    connect(issues, &QTreeWidget::itemDoubleClicked, this, &BuildDialog::navigate);
    connect(browser.preview->source, &RawEdit::edited, this, &BuildDialog::invalidate);
    connect(browser.view()->model(), &QAbstractItemModel::modelReset, this, [this] {
        invalidate();
        // Browser repopulates the model after reset. Discard in-flight word
        // counts and recount using the new file revisions after it returns.
        ++counting;
        if (isVisible()) {
            counts.clear();
            updateSelection();
            QTimer::singleShot(0, this, [this] {
                if (isVisible())
                    count();
            });
        }
    });
    connect(&monitor, &QTimer::timeout, this, [this] {
        if (!stale && !fresh())
            invalidate();
    });
}
void BuildDialog::present() {
    if (current && !fresh())
        invalidate();
    if (!window.compiling)
        refresh();
    show();
    raise();
    activateWindow();
}
void BuildDialog::refresh() {
    const auto &files = browser.projectFiles();
    Catalog book(files);
    structure = files.read("structure.toml", 8388608);
    profiles.clear();
    QStringList invalid;
    static const QRegularExpression slug("\\A[a-z0-9][a-z0-9_-]*\\z");
    for (auto path : book.disk.children.value("export-profiles")) {
        if (!path.endsWith(".toml"))
            continue;
        auto name = path.section('/', -1).chopped(5);
        auto b = browser.documents.find(path);
        auto value = formatOf(b && b->dirty() ? b->bytes : files.read(path, 8388608).bytes);
        if (!slug.match(name).hasMatch() || !QStringList{"epub", "odt", "pdf"}.contains(value))
            invalid << path;
        else
            profiles[value] << name;
    }
    if (!current && !stale) {
        status->setText(!book.hasStructure ? "Repair structure.toml or run validation for details."
                        : invalid.empty()  ? "Validate checks the entire active project. "
                                             "Double-click a diagnostic to open its source."
                                           : "Check profile files · " + invalid.join(", "));
    }
    QSignalBlocker guard(tree);
    leaves.clear();
    narrative.clear();
    back.clear();
    counts.clear();
    tree->clear();
    auto add = [&](auto &self, QTreeWidgetItem *parent, QString path) -> void {
        auto reg = book.registered.value(path);
        if (!reg.active || !book.registered.contains(path))
            return;
        auto item = new QTreeWidgetItem(parent, {path.section('/', -1)});
        item->setData(0, Qt::UserRole, path);
        item->setToolTip(0, (path + "\n" + reg.heading).toHtmlEscaped());
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        if (reg.scene) {
            item->setCheckState(0, Qt::Checked);
            leaves[path] = item;
            narrative << path;
        } else {
            item->setFlags(item->flags() | Qt::ItemIsAutoTristate);
            for (auto child : book.disk.children.value(path))
                self(self, item, child);
            item->setCheckState(0, Qt::Checked);
            if (!item->childCount())
                delete item;
        }
    };
    for (auto path : book.disk.children.value("manuscript"))
        add(add, tree->invisibleRootItem(), path);
    for (auto i = book.registered.cbegin(); i != book.registered.cend(); ++i)
        if (i->scene && i->active && i.key().startsWith("backmatter/"))
            back << i.key();
    tree->expandToDepth(0);
    partial->setChecked(false);
    if (!profiles.contains(target->currentText().toLower()) && !profiles.empty())
        target->setCurrentText(profiles.firstKey().toUpper());
    updateProfiles();
    count();
}
void BuildDialog::updateProfiles() {
    QSignalBlocker guard(profile);
    auto previous = profile->currentText();
    profile->clear();
    auto format = target->currentText().toLower();
    profile->addItems(profiles.value(format));
    if (profile->count())
        profile->setCurrentIndex(0);
    profile->setCurrentText(format == "pdf" ? "paperback" : format);
    profile->setCurrentText(previous);
    profile->setPlaceholderText("No matching profile");
    updateSelection();
}
QStringList BuildDialog::selected() const {
    QStringList out;
    for (auto &path : narrative)
        if (leaves.value(path)->checkState(0) == Qt::Checked)
            out << path;
    return out;
}
void BuildDialog::updateSelection() {
    auto paths = selected();
    bool some = partial->isChecked() || paths.size() != narrative.size();
    auto sum = [this](QStringList paths) {
        qint64 n = 0;
        bool incomplete = false;
        for (auto path : paths) {
            if (!counts.contains(path))
                return QString("counting…");
            if (counts[path] < 0)
                incomplete = true;
            else
                n += counts[path];
        }
        return formatWordCount(n) + (incomplete ? " (incomplete)" : "");
    };
    QString text = QString("%1 of %2 scenes · %3 narrative words")
                       .arg(paths.size())
                       .arg(narrative.size())
                       .arg(sum(paths));
    if (!some) {
        if (!back.empty())
            text += "\nBack matter · " + sum(back);
        if (counts.contains("dedication.txt"))
            text += "\nDedication · " + sum({"dedication.txt"});
    }
    totals->setText(text);
    scope->setText(some ? "Partial · Original chapter numbers. No part headings, cover, front "
                          "matter, contents or back matter. EPUB navigation remains."
                        : "Full book · Includes profile-controlled front matter and back matter.");
    validate->setEnabled(!window.compiling &&
                         (allProfiles->isChecked() || profile->currentIndex() >= 0));
    build->setEnabled(!window.compiling && !paths.empty() && profile->currentIndex() >= 0 &&
                      !browser.locked);
}
void BuildDialog::count() {
    auto ticket = ++counting;
    auto paths = narrative + back;
    if (!browser.projectFiles().read("dedication.txt", 8388608).missing)
        paths << "dedication.txt";
    QMap<QString, QByteArray> dirty;
    for (auto path : paths)
        if (auto b = browser.documents.find(path); b && b->dirty())
            dirty[path] = b->bytes;
    auto registry = browser.documents.registry;
    if (auto b = browser.documents.find("markup.toml"); b && b->dirty())
        registry = Registry::read(b->bytes);
    auto worker = new QFutureWatcher<QMap<QString, int>>(this);
    connect(worker, &QFutureWatcherBase::finished, this, [this, worker, ticket] {
        worker->deleteLater();
        if (ticket != counting)
            return;
        counts = worker->result();
        QSignalBlocker guard(tree);
        for (auto path : narrative)
            leaves[path]->setText(1, counts[path] < 0 ? "?" : formatWordCount(counts[path]));
        updateSelection();
    });
    worker->setFuture(QtConcurrent::run([paths, dirty, registry, root = window.root] {
        ProjectFiles files(root);
        QMap<QString, int> result;
        for (auto path : paths) {
            Source s;
            if (dirty.contains(path))
                s.bytes = dirty[path];
            else
                s = files.read(path, 8388608);
            result[path] = s.missing || !s.error.isEmpty() ? -1 : proseWords(s.bytes, registry);
        }
        return result;
    }));
}
QString BuildDialog::choose() {
    auto ext = target->currentText().toLower();
    return QFileDialog::getSaveFileName(this, "Save build as", profile->currentText() + "." + ext,
                                        target->currentText() + " (*." + ext + ")");
}
bool BuildDialog::fresh() const {
    ProjectFiles disk(window.root);
    auto now = disk.scan(ProjectFiles::Scope::CompilerInputs);
    return now.warnings.empty() && now.entries == inputs && browser.documents.dirty().empty();
}
void BuildDialog::invalidate() {
    if (!current && !window.compiling)
        return;
    current = false;
    stale = true;
    browser.diagnostics({}, false);
    retry->hide();
    openCopy->hide();
    if (cli && cli->busy())
        cli->invalidate();
    if (copying)
        copying->cancelled = true;
    issues->setEnabled(false);
    status->setText("Results are stale. Run validation again.");
}
void BuildDialog::freeze(bool busy) {
    auto e = browser.preview->source;
    window.compiling = busy;
    if (busy) {
        cancelled = false;
        readOnly = e->isReadOnly();
        wasLocked = browser.locked;
        browser.locked = true;
        e->setReadOnly(true);
        monitor.start(700);
    } else {
        monitor.stop();
        browser.locked = wasLocked;
        e->setReadOnly(readOnly);
    }
    options->setEnabled(!busy);
    stop->setText(busy ? "Cancel" : "Close");
    stop->setEnabled(true);
    retry->setEnabled(!busy);
    updateSelection();
}
void BuildDialog::reject() {
    if (window.compiling)
        return cancel();
    QDialog::reject();
}
void BuildDialog::cancel() {
    cancelled = true;
    if (cli)
        cli->cancel();
    if (copying)
        copying->cancelled = true;
    stop->setEnabled(false);
    status->setText("Cancelling…");
}
void BuildDialog::submit(bool exporting, QString filename) {
    if (window.compiling)
        return;
    auto paths = selected();
    auto format = target->currentText().toLower();
    auto name = profile->currentText();
    bool every = !exporting && allProfiles->isChecked();
    if (exporting && paths.empty())
        return status->setText("Select at least one active scene.");
    if (!every && name.isEmpty())
        return status->setText("Choose a matching profile.");
    OutputFile requested;
    if (exporting) {
        if (filename.isEmpty())
            filename = choose();
        if (filename.isEmpty())
            return;
        auto error = Delivery::choose(window.root, filename, format, requested);
        if (!error.isEmpty())
            return status->setText(error);
    }
    if (window.client && window.client->busy())
        return status->setText("The project check is still running. Try again when it finishes.");
    if (!window.sync(true))
        return status->setText("Resolve unsaved changes before continuing.");
    const auto &files = browser.projectFiles();
    auto snapshot = files.scan(ProjectFiles::Scope::CompilerInputs);
    if (!snapshot.warnings.empty())
        return status->setText(snapshot.warnings.first());
    if ((exporting && structure != files.read("structure.toml", 8388608)) ||
        (!every && formatOf(files.read(profilePath(name), 8388608).bytes) != format)) {
        refresh();
        return status->setText(
            "Structure or profile changed. Review the refreshed selection and try again.");
    }
    if (exporting && browser.locked)
        return status->setText("Unsupported schema. Repair the project before building.");
    QStringList args = exporting ? QStringList{"build", format} : QStringList{"validate"};
    if (every)
        args << "--all-export-profiles";
    else
        args << "--export-profile" << name;
    if (strict->isChecked())
        args << "--strict";
    if (exporting && (partial->isChecked() || paths.size() != narrative.size()))
        for (auto path : paths)
            args << "--scene" << path;
    destination = requested;
    inputs = snapshot.entries;
    ++revision;
    current = stale = false;
    retry->hide();
    openCopy->hide();
    issues->clear();
    issues->setEnabled(true);
    browser.diagnostics({}, false);
    log->clear();
    log->appendPlainText(QString::fromUtf8(
        QJsonDocument(QJsonArray::fromStringList(
                          QStringList{"--format", "ndjson", "--project", window.root} + args))
            .toJson(QJsonDocument::Compact)));
    freeze(true);
    status->setText("Starting compiler…");
    cli = new CliClient(window.overrideCli.isEmpty() ? window.settings.cli : window.overrideCli,
                        this);
    connect(cli, &CliClient::phaseStarted, this, [this](quint64, QString phase) {
        log->appendPlainText(phase);
        if (!cancelled && !stale)
            status->setText("Running · " + phase);
    });
    connect(cli, &CliClient::finished, this, &BuildDialog::finish);
    cli->start({window.root, args, revision});
}
void BuildDialog::finish(const Result &result) {
    cli->deleteLater();
    cli = nullptr;
    auto args = result.request.arguments;
    bool validation = args.first() == "validate";
    if (!result.standardError.isEmpty())
        log->appendPlainText("stderr\n" + QString::fromUtf8(result.standardError));
    if (result.logTruncated)
        log->appendPlainText("stderr truncated");
    if (!result.message.isEmpty())
        log->appendPlainText(result.message);
    if (!stale &&
        (result.request.revision != revision || result.request.root != window.root || !fresh()))
        invalidate();
    bool ok = result.outcome == Outcome::Success;
    if (stale || cancelled || (!ok && result.outcome != Outcome::Rejected)) {
        freeze(false);
        status->setText(result.outcome == Outcome::CleanupError ? result.message
                        : stale     ? "Inputs changed. Results are stale."
                        : cancelled ? "Cancelled."
                                    : result.message);
        return;
    }
    current = true;
    const auto theme = window.settings.theme();
    int warnings = 0, errors = 0;
    for (const auto &event : result.events) {
        if (event["event"] != "diagnostic")
            continue;
        auto path = event["file"].toString();
        auto span = event["span"].toObject();
        auto severity = event["severity"].toString();
        auto location = path.isEmpty() ? QString("Project") : path;
        if (!span.empty())
            location += QString(" · %1:%2")
                            .arg(span["start_line"].toInteger())
                            .arg(span["start_column"].toInteger());
        auto text =
            event["code"].toString() + " · " + event["message"].toString() + "\n" + location;
        auto row = new QTreeWidgetItem(issues, {severity, text});
        row->setData(0, Qt::UserRole, event);
        row->setToolTip(1, text.toHtmlEscaped());
        if (severity == "error") {
            ++errors;
            row->setForeground(0, theme.error);
        }
        if (severity == "warning") {
            ++warnings;
            row->setForeground(0, theme.warning);
        }
        log->appendPlainText(severity + " · " + text);
    }
    browser.diagnostics(result.events, ok && validation);
    auto summary = QString("%1 errors · %2 warnings").arg(errors).arg(warnings);
    log->appendPlainText(summary);
    if (!ok || validation) {
        status->setText((ok ? "Validation passed · " : "Compiler rejected the project · ") +
                        summary);
        freeze(false);
        return;
    }
    auto path = result.artifacts.value(0)["path"].toString();
    auto problem = Delivery::published(window.root, path, args.value(1), artifact);
    if (result.artifacts.size() != 1 || !problem.isEmpty()) {
        freeze(false);
        return status->setText("Could not verify compiler output. " + problem);
    }
    log->appendPlainText("Published · " + artifact.path);
    copy();
}
void BuildDialog::copy() {
    status->setText("Copying verified output…");
    retry->hide();
    copying = std::make_shared<Delivery>(artifact, destination);
    auto worker = new QFutureWatcher<QString>(this);
    connect(worker, &QFutureWatcherBase::finished, this, [this, worker] {
        worker->deleteLater();
        auto problem = worker->result();
        if (!fresh())
            invalidate();
        if (stale)
            problem = "Inputs changed. Build is stale.";
        else if (cancelled)
            problem = "Copy cancelled.";
        else if (problem.isEmpty())
            problem = copying->commit();
        copying.reset();
        freeze(false);
        if (!problem.isEmpty()) {
            status->setText(problem + " Compiler output · " + artifact.path);
            retry->setVisible(!stale);
        } else {
            status->setText("Saved · " + destination.path);
            openCopy->show();
        }
        log->appendPlainText(status->text());
    });
    worker->setFuture(QtConcurrent::run([task = copying] { return task->stage(); }));
}
void BuildDialog::navigate(QTreeWidgetItem *item) {
    if (window.compiling || !current)
        return;
    if (!fresh())
        return invalidate();
    auto event = item->data(0, Qt::UserRole).toJsonObject();
    auto path = event["file"].toString();
    if (!inputs.contains(path) || inputs[path].type != Entry::File)
        return;
    browser.reveal(path);
    auto editor = browser.preview->source;
    auto b = browser.documents.find(path);
    if (editor->filename() == path && b) {
        auto span = event["span"].toObject();
        if (!span.empty()) {
            if (b->saved.stamp != inputs[path].stamp || b->dirty())
                return invalidate();
            auto start = span["start_byte"].toInteger(), end = span["end_byte"].toInteger();
            auto valid = [&](qint64 pos) {
                return pos >= 0 && pos <= b->bytes.size() &&
                       (pos == b->bytes.size() || (b->bytes[pos] & 0xc0) != 0x80);
            };
            if (!valid(start) || !valid(end))
                return status->setText("Invalid diagnostic byte range.");
            int from = b->position(start), to = b->position(end);
            if (editor->isFormatted()) {
                const auto &view = editor->view();
                auto first = view.position(start), last = view.position(end);
                if (first < last && view.cells[first].lo == start &&
                    view.cells[last - 1].hi == end) {
                    from = first;
                    to = last;
                } else {
                    // Hidden delimiters have no exact visible range.
                    editor->revealMode(false);
                }
            }
            auto cursor = editor->textCursor();
            cursor.setPosition(from);
            cursor.setPosition(to, QTextCursor::KeepAnchor);
            editor->setTextCursor(cursor);
            editor->ensureCursorVisible();
        }
        editor->setFocus();
    }
    accept();
}
} // namespace rustaaja
