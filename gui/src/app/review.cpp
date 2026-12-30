#include "app/review.h"
#include "app/browser.h"
#include "cli/client.h"
#include <QCheckBox>
#include <QComboBox>
#include <QCryptographicHash>
#include <QDateTime>
#include <QFileDialog>
#include <QHeaderView>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QMessageBox>
#include <QProcess>
#include <QPushButton>
#include <QScrollBar>
#include <QSplitter>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <limits>

namespace rustaaja {
namespace {
QLabel *label(const QString &name) {
    auto l = new QLabel;
    l->setObjectName(name);
    l->setTextFormat(Qt::PlainText);
    l->setTextInteractionFlags(Qt::TextSelectableByMouse);
    l->setWordWrap(true);
    return l;
}
QString date(const QJsonValue &value) {
    return value.isDouble() ? QDateTime::fromSecsSinceEpoch(value.toInteger())
                                  .toLocalTime()
                                  .toString("yyyy-MM-dd HH:mm:ss")
                            : "Unknown time";
}
QString duration(const QJsonObject &r) {
    auto s = r["elapsed_seconds"].toInteger();
    return QString("%1h %2m %3s").arg(s / 3600).arg((s / 60) % 60).arg(s % 60);
}
QString proportion(qint64 done, qint64 total) {
    if (total <= 0 || done < 0 || done > total || done > std::numeric_limits<qint64>::max() / 1000)
        return "—";
    auto tenths = done * 1000 / total;
    return QString("%1.%2% (%3/%4)").arg(tenths / 10).arg(tenths % 10).arg(done).arg(total);
}
QString screening(const QJsonObject &r) {
    if (!r["planned"].isDouble())
        return QString("%1 checks, total unknown").arg(r["screened"].toInteger());
    return proportion(r["screened"].toInteger(), r["planned"].toInteger());
}
bool needsCorrection(const QJsonObject &finding) {
    return finding["decision"].toString() == "correct" && !finding["addressed"].toBool();
}
QString title(const QJsonObject &r) {
    if (r.contains("unreadable"))
        return r["id"].toString() + "  ·  Unreadable";
    return QString("%1  ·  %2  ·  %3  ·  %4  ·  %5 unreviewed  ·  %6 screened%7")
        .arg(date(r["started_at"]), r["overnight"].toBool() ? "Overnight" : "Single sweep",
             r["status"].toString(), duration(r),
             QString("%1/%2").arg(r["open"].toInteger()).arg(r["total"].toInteger()),
             r["planned"].isDouble() ? screening(r).section(' ', 0, 0)
                                     : QString("%1 checks").arg(r["screened"].toInteger()),
             r.contains("standalone") ? "  ·  Opened file"
             : r["linked"].toBool()   ? ""
                                      : "  ·  Unlinked");
}
QString revision(const QByteArray &bytes) {
    // The CLI's scene revision hashes the JSON string, including its quotes.
    const auto json = QJsonDocument(QJsonArray{decode(bytes)}).toJson(QJsonDocument::Compact);
    return QString::fromLatin1(
        QCryptographicHash::hash(QByteArrayView(json).sliced(1, json.size() - 2),
                                 QCryptographicHash::Sha256)
            .toHex());
}
QString filterPath(QTreeWidget *tree) {
    return tree->currentItem() ? tree->currentItem()->data(0, Qt::UserRole).toString() : QString();
}
constexpr int PathRole = Qt::UserRole, FindingRole = Qt::UserRole + 1;
QStringList problems(const QJsonObject &s) {
    QStringList issues;
    if (!s["error"].toString().isEmpty())
        issues << s["error"].toString();
    if (s["pending"].toInt() > 0)
        issues << QString("%1 pending").arg(s["pending"].toInt());
    if (s["unresolved"].toInt() > 0)
        issues << QString("%1 unverified").arg(s["unresolved"].toInt());
    const auto gaps = s["gaps"].toObject();
    for (auto it = gaps.begin(); it != gaps.end(); ++it)
        if (!it.key().startsWith("repeat-"))
            issues << it.value().toString();
    return issues;
}
} // namespace

ReviewDialog::ReviewDialog(Browser &book, QWidget *parent) : QDialog(parent), browser(book) {
    setWindowTitle("Proofreading");
    setObjectName("proofreadingReview");
    setWindowFlag(Qt::WindowMinMaxButtonsHint);
    resize(1060, 670);
    auto layout = new QVBoxLayout(this);
    layout->setContentsMargins(16, 14, 16, 14);
    layout->setSpacing(10);
    auto row = new QHBoxLayout;
    row->addWidget(new QLabel("Run"));
    runs = new QComboBox;
    runs->setObjectName("reviewRuns");
    runs->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    runs->setMinimumContentsLength(18);
    row->addWidget(runs, 1);
    open = new QPushButton("Open…");
    open->setObjectName("openReport");
    open->setToolTip("Open a saved report.json from another location.");
    row->addWidget(open);
    local = new QPushButton("Local runs");
    local->setObjectName("localRuns");
    row->addWidget(local);
    allRuns = new QCheckBox("All projects");
    allRuns->setToolTip("Show unlinked and moved reports without revealing their evidence.");
    row->addWidget(allRuns);
    refresh = new QPushButton("Refresh");
    row->addWidget(refresh);
    link = new QPushButton("Link to project…");
    row->addWidget(link);
    remove = new QPushButton("Delete run…");
    remove->setObjectName("deleteRun");
    row->addWidget(remove);
    layout->addLayout(row);
    summary = label("reviewSummary");
    coverage = label("reviewCoverage");
    layout->addWidget(summary);
    auto filters = new QHBoxLayout;
    filters->addWidget(coverage, 1);
    correctOnly = new QCheckBox("Correct findings only");
    correctOnly->setObjectName("correctOnly");
    correctOnly->setToolTip("Show correct findings that still need attention.");
    filters->addWidget(correctOnly);
    layout->addLayout(filters);
    connect(correctOnly, &QCheckBox::toggled, this, [this] {
        notice->clear();
        populateTree();
        populateResults();
    });
    auto split = new QSplitter;
    tree = new QTreeWidget;
    tree->setObjectName("reviewTree");
    tree->setHeaderLabels({"Files", "Status"});
    tree->header()->setSectionResizeMode(0, QHeaderView::Interactive);
    tree->setColumnWidth(0, 195);
    tree->setIndentation(13);
    tree->setUniformRowHeights(true);
    tree->setMinimumWidth(180);
    results = new QTreeWidget;
    results->setObjectName("reviewFindings");
    results->setHeaderLabels({"File", "Line:Col", "Check", "Decision", "Evidence"});
    results->setColumnWidth(0, 116);
    results->setColumnWidth(1, 78);
    results->setColumnWidth(2, 145);
    results->setColumnWidth(3, 144);
    results->setRootIsDecorated(false);
    results->setUniformRowHeights(true);
    results->setAlternatingRowColors(true);
    results->setSelectionBehavior(QAbstractItemView::SelectRows);
    split->addWidget(tree);
    split->addWidget(results);
    for (auto list : {tree, results})
        list->setStyleSheet("QTreeView::item { padding: 4px 2px; }");
    split->setSizes({375, 645});
    layout->addWidget(split, 1);
    detail = label("reviewEvidence");
    detail->setMinimumHeight(60);
    layout->addWidget(detail);
    auto footer = new QHBoxLayout;
    notice = label("reviewNotice");
    footer->addWidget(notice, 1);
    auto addDecision = [&](QString id, QString label, QString explanation) {
        auto button = new QPushButton(label);
        button->setObjectName(id);
        button->setToolTip(explanation);
        decisions.insert(id, button);
        footer->addWidget(button);
        connect(button, &QPushButton::clicked, this, [this, id] { mark("classify", id); });
    };
    addDecision("correct", "Correct finding",
                "The issue is real. This records your decision without editing the text.");
    addDecision("false-positive", "False positive", "The reported issue is absent.");
    addDecision("intentional", "Intentional", "The irregularity is intentional.");
    resolve = new QPushButton("Resolve");
    resolve->setObjectName("resolveFinding");
    resolve->setToolTip("Mark this issue handled and keep its Correct finding label.");
    footer->addWidget(resolve);
    connect(resolve, &QPushButton::clicked, this, [this] { mark("resolve"); });
    reopen = new QPushButton("Reopen");
    reopen->setObjectName("reopenFinding");
    footer->addWidget(reopen);
    connect(reopen, &QPushButton::clicked, this, [this] { mark("reopen"); });
    layout->addLayout(footer);
    for (auto button : findChildren<QPushButton *>())
        button->setAutoDefault(false);
    connect(open, &QPushButton::clicked, this, [this] {
        QFileDialog picker(this, "Open proofreading report",
                           selectedReport.isEmpty() ? browser.projectFiles().path()
                                                    : QFileInfo(selectedReport).absolutePath(),
                           "Proofreading report (report.json)");
        picker.setFileMode(QFileDialog::ExistingFile);
        picker.setFilter(picker.filter() | QDir::Hidden);
        if (!picker.exec() || picker.selectedFiles().isEmpty())
            return;
        const QString file = picker.selectedFiles().first();
        request(
            {"show"},
            [this, file](QJsonObject data) {
                selectedReport = file;
                QSignalBlocker guard(runs);
                runs->clear();
                runs->addItem(title(data));
                tree->clear();
                display(data, false);
            },
            file);
    });
    connect(local, &QPushButton::clicked, this, &ReviewDialog::listRuns);
    connect(refresh, &QPushButton::clicked, this, &ReviewDialog::refreshRuns);
    connect(allRuns, &QCheckBox::toggled, this, &ReviewDialog::listRuns);
    connect(runs, &QComboBox::currentIndexChanged, this, &ReviewDialog::openRun);
    connect(link, &QPushButton::clicked, this, [this] { confirm(false); });
    connect(remove, &QPushButton::clicked, this, [this] { confirm(true); });
    connect(tree, &QTreeWidget::currentItemChanged, this, &ReviewDialog::populateResults);
    connect(results, &QTreeWidget::currentItemChanged, this, &ReviewDialog::describe);
    connect(results, &QTreeWidget::itemClicked, this, &ReviewDialog::navigate);
    connect(results, &QTreeWidget::itemActivated, this, &ReviewDialog::navigate);
    recount.setSingleShot(true);
    recount.setInterval(350);
    connect(browser.preview->source, &RawEdit::edited, this, [this] {
        if (isVisible())
            recount.start();
    });
    connect(&recount, &QTimer::timeout, this, [this] {
        if (run.contains("scenes"))
            populateTree();
    });
    connect(
        browser.view()->model(), &QAbstractItemModel::modelReset, this,
        [this] {
            if (isVisible() && run.contains("scenes") && !process)
                request({"show", run["id"].toString()},
                        [this](QJsonObject data) { display(data, true); });
        },
        Qt::QueuedConnection);
    controls();
}
ReviewDialog::~ReviewDialog() {
    if (process) {
        process->disconnect(this);
        // Let a pending mutation finish if the project closes immediately after confirmation.
        if (process->property("writing").toBool() && process->waitForFinished(5000))
            return;
        process->kill();
        process->waitForFinished(1000);
    }
}
void ReviewDialog::present(const QString &configured) {
    cli = locateCli(configured);
    show();
    raise();
    activateWindow();
    refreshRuns();
}
void ReviewDialog::refreshRuns() {
    if (selectedReport.isEmpty())
        listRuns();
    else
        request({"show", run["id"].toString()}, [this](QJsonObject data) { display(data, true); });
}
void ReviewDialog::controls() {
    const bool ready = !process, linked = run["linked"].toBool(), idle = !run["active"].toBool();
    const bool external = !selectedReport.isEmpty();
    open->setEnabled(ready);
    local->setVisible(external);
    local->setEnabled(ready);
    allRuns->setVisible(!external);
    remove->setVisible(!external);
    runs->setToolTip(selectedReport.toHtmlEscaped());
    runs->setEnabled(ready && runs->count());
    refresh->setEnabled(ready);
    allRuns->setEnabled(ready);
    link->setVisible(!external && run.contains("token") && !linked);
    link->setEnabled(ready && idle);
    remove->setEnabled(!external && ready && idle && linked);
    auto item = results->currentItem();
    auto finding = item ? item->data(0, FindingRole).toJsonObject() : QJsonObject{};
    const bool editable =
        ready && idle && item && !run["standalone"].toBool() && run.contains("total");
    for (auto it = decisions.cbegin(); it != decisions.cend(); ++it)
        it.value()->setEnabled(editable && finding["decision"].toString() != it.key());
    correctOnly->setEnabled(ready && run.contains("scenes"));
    resolve->setEnabled(editable && needsCorrection(finding) && finding.contains("addressed"));
    reopen->setToolTip(finding["addressed"].toBool() ? "Return this issue to the correction list."
                                                     : "Clear this decision.");
    reopen->setEnabled(editable && finding["resolved"].toBool());
}
void ReviewDialog::request(QStringList args, std::function<void(QJsonObject)> done, QString file) {
    if (process)
        return;
    if (cli.isEmpty()) {
        notice->setText("Choose a proofreading-enabled Rustaaja CLI in Options.");
        return;
    }
    auto job = new QProcess(this);
    process = job;
    controls();
    const bool reading = args.first() == "list" || args.first() == "show";
    job->setProperty("writing", !reading);
    notice->setText(reading ? "Reading saved runs…" : "Updating run…");
    auto finish = [this, job, done = std::move(done)](bool ok) {
        if (job != process)
            return;
        job->deleteLater();
        process = nullptr;
        controls();
        const auto data = QJsonDocument::fromJson(job->readAllStandardOutput()).object();
        if (!ok || data["version"].toInt() != 1 ||
            (data.contains("scenes") && !data.contains("total"))) {
            auto error = QString::fromUtf8(job->readAllStandardError()).trimmed().left(300);
            if (!error.startsWith("proofread review:"))
                error =
                    "Cannot read reports. Check the CLI path and local proofreading build option.";
            notice->setText(error);
            return;
        }
        notice->clear();
        done(data);
    };
    connect(job, &QProcess::errorOccurred, this, [finish](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart)
            finish(false);
    });
    connect(job, &QProcess::finished, this, [finish](int code, QProcess::ExitStatus exit) {
        finish(code == 0 && exit == QProcess::NormalExit);
    });
    // A configured executable may be incompatible or hang. Never interrupt a write on a timer.
    if (reading)
        QTimer::singleShot(60000, job, [job] {
            if (job->state() != QProcess::NotRunning)
                job->kill();
        });
    if (args.first() != "list") {
        if (file.isEmpty())
            file = selectedReport;
        if (!file.isEmpty())
            args = QStringList{"--report", file} + args;
    }
    job->start(cli, QStringList{"--project", browser.projectFiles().path(), "proofread", "review"} +
                        args);
}
void ReviewDialog::listRuns() {
    if (process)
        return;
    auto previous = run["id"].toString();
    QStringList args{"list"};
    if (allRuns->isChecked())
        args << "--all";
    request(args, [this, previous](QJsonObject reply) {
        selectedReport.clear();
        QSignalBlocker guard(runs);
        runs->clear();
        for (const auto item : reply["runs"].toArray()) {
            auto r = item.toObject();
            runs->addItem(title(r), r);
            if (r["id"].toString() == previous)
                runs->setCurrentIndex(runs->count() - 1);
        }
        openRun();
    });
}
void ReviewDialog::openRun() {
    run = runs->currentData().toJsonObject();
    scenes.clear();
    tree->clear();
    results->clear();
    coverage->clear();
    detail->clear();
    summary->clear();
    summary->setToolTip({});
    notice->clear();
    controls();
    if (run.isEmpty()) {
        summary->setText("No saved runs found for this project. Open a report.json file or "
                         "check All projects.");
        return;
    }
    if (run.contains("unreadable")) {
        summary->setText(run["unreadable"].toString());
        return;
    }
    if (!run["linked"].toBool()) {
        summary->setText(QString("Unlinked run %1  ·  %2 of %3 files match this book exactly. Link "
                                 "it to review the findings.")
                             .arg(run["id"].toString())
                             .arg(run["matching"].toInt())
                             .arg(run["files"].toInt()));
        coverage->setText("Screening  " + screening(run));
        return;
    }
    request({"show", run["id"].toString()}, [this](QJsonObject data) { display(data, false); });
}
void ReviewDialog::display(const QJsonObject &report, bool keepSelection) {
    const int row = keepSelection ? results->indexOfTopLevelItem(results->currentItem()) : -1;
    const auto scroll = results->verticalScrollBar()->value();
    run = report;
    QSignalBlocker guard(runs);
    runs->setItemText(runs->currentIndex(), title(run));
    auto info = run;
    info.remove("scenes");
    runs->setItemData(runs->currentIndex(), info);
    scenes.clear();
    for (const auto scene : run["scenes"].toArray()) {
        const auto s = scene.toObject();
        scenes.insert(s["path"].toString(), s);
    }
    QStringList checks;
    for (const auto group : run["groups"].toArray())
        for (const auto check : group.toArray())
            checks << check.toString();
    auto text =
        QString("Screening  %1    ·    %2 files    ·    %3 pending verification    ·    %4")
            .arg(screening(run))
            .arg(scenes.size())
            .arg(run["pending"].toInt())
            .arg(checks.size() == 1 ? checks.first() : QString("%1 checks").arg(checks.size()));
    if (!selectedReport.isEmpty()) {
        text += QString("\n%1 of %2 files match this book exactly.")
                    .arg(run["matching"].toInt())
                    .arg(scenes.size());
        if (run["standalone"].toBool())
            text += " Standalone copy · read-only";
    }
    if (!run["error"].toString().isEmpty())
        text += "\n" + run["error"].toString();
    summary->setText(text);
    summary->setToolTip(("Run " + run["id"].toString() + "\nLast checkpoint  " +
                         date(run["checkpoint_at"]) + "\n" + checks.join(", "))
                            .toHtmlEscaped());
    populateTree();
    populateResults();
    if (row >= 0 && results->topLevelItemCount()) {
        results->setCurrentItem(results->topLevelItem(qMin(row, results->topLevelItemCount() - 1)));
        results->verticalScrollBar()->setValue(scroll);
    }
    controls();
}
void ReviewDialog::populateTree() {
    QSignalBlocker guard(tree);
    const auto selected = filterPath(tree);
    const auto scroll = tree->verticalScrollBar()->value();
    QSet<QString> collapsed;
    for (QTreeWidgetItemIterator it(tree); *it; ++it)
        if ((*it)->childCount() && !(*it)->isExpanded())
            collapsed.insert((*it)->data(0, PathRole).toString());
    tree->clear();
    order.clear();
    names.clear();
    auto all = new QTreeWidgetItem(tree, {"All files"});
    auto selection = all;
    QSet<QString> present;
    struct Counts {
        int open = 0, incomplete = 0;
        void add(Counts other) {
            open += other.open;
            incomplete += other.incomplete;
        }
    };
    int total = 0, screened = 0, empty = 0, extras = 0;
    const bool dark = palette().color(QPalette::Base).lightness() < 128;
    auto state = [&](QTreeWidgetItem *item, const QString &path, bool missing) {
        const auto s = scenes.value(path);
        present.insert(path);
        order << path;
        names.insert(path, item->text(0));
        auto b = browser.documents.find(path);
        const bool current =
            !missing && !s.isEmpty() &&
            (b ? revision(b->bytes) == s["revision"].toString() : s["current"].toBool());
        const bool complete = current && s["complete"].toBool();
        const bool noText = complete && s["windows"].toInt() == 0;
        if (!missing && path.startsWith("manuscript/")) {
            if (noText)
                ++empty;
            else {
                ++total;
                if (complete)
                    ++screened;
            }
        } else if (!missing && !s.isEmpty())
            ++extras;
        auto issues = problems(s);
        const auto findings = s["findings"].toArray();
        int open = 0;
        for (auto f : findings)
            if (correctOnly->isChecked() ? needsCorrection(f.toObject())
                                         : !f.toObject()["resolved"].toBool())
                ++open;
        const bool clean = complete && issues.isEmpty() && !noText;
        QString status;
        if (missing)
            status = "Missing";
        else if (s.isEmpty())
            status = "Not scanned";
        else if (!s["error"].toString().isEmpty())
            status = "Failed";
        else if (!current)
            status = "Changed";
        else if (noText)
            status = "No text";
        else if (!complete)
            status = s["screened"].toInt() ? "Partial" : "Not scanned";
        else if (!issues.isEmpty())
            status = "Incomplete";
        else if (!open)
            status = findings.isEmpty()         ? "Clean"
                     : correctOnly->isChecked() ? "None pending"
                                                : "Reviewed";
        const auto gaps = s["gaps"].toObject();
        for (auto it = gaps.begin(); it != gaps.end(); ++it)
            if (it.key().startsWith("repeat-"))
                issues << "Optional reread: " + it.value().toString();
        if (open)
            status = QString("%1 open").arg(open) + (status.isEmpty() ? "" : " · " + status);
        const auto background = open    ? (dark ? "#70551a" : "#ffeb99")
                                : clean ? (dark ? "#215239" : "#c8eed2")
                                        : (dark ? "#383e44" : "#e4e6ea");
        item->setText(1, status);
        for (int i = 0; i < 2; ++i) {
            item->setBackground(i, QColor(background));
            item->setForeground(i, QColor(dark ? "#ffffff" : "#18222b"));
            item->setToolTip(i, (QStringList{path, status} + issues).join("\n").toHtmlEscaped());
        }
        item->setData(0, PathRole, path);
        if (path == selected)
            selection = item;
        return Counts{open, !clean && !noText ? 1 : 0};
    };
    auto folder = [&](QTreeWidgetItem *item, const QString &path, Counts counts) {
        item->setData(0, PathRole, path);
        item->setText(1, QString("%1 open").arg(counts.open) +
                             (counts.incomplete ? QString(" · %1 incomplete").arg(counts.incomplete)
                                                : QString()));
        item->setToolTip(1, item->text(1));
        item->setExpanded(!collapsed.contains(path));
        if (path == selected)
            selection = item;
    };
    const auto model = browser.view()->model();
    auto visit = [&](auto &self, QModelIndex parent, QTreeWidgetItem *branch) -> Counts {
        Counts counts;
        for (int row = 0; row < model->rowCount(parent); ++row) {
            const auto idx = model->index(row, 0, parent);
            const auto path = idx.data(Browser::Path).toString();
            if (!parent.isValid() && path != "manuscript" && path != "backmatter" &&
                path != "dedication.txt")
                continue;
            if (path == "dedication.txt" && !scenes.contains(path))
                continue;
            const auto kind = idx.data(Browser::Kind).toInt();
            const auto visual = idx.data(Browser::VisualName).toString();
            if (kind == Entry::Directory) {
                auto item = new QTreeWidgetItem(branch, {visual});
                const auto nested = self(self, idx, item);
                folder(item, path, nested);
                counts.add(nested);
            } else if (path.endsWith(".txt")) {
                auto item = new QTreeWidgetItem(branch, {visual});
                counts.add(state(item, path, kind != Entry::File));
            }
        }
        return counts;
    };
    auto counts = visit(visit, {}, all);
    QTreeWidgetItem *missing = nullptr;
    for (auto it = scenes.cbegin(); it != scenes.cend(); ++it) {
        if (present.contains(it.key()))
            continue;
        if (!missing) {
            missing = new QTreeWidgetItem(all, {"Missing or moved"});
            missing->setData(0, PathRole, "#missing");
            missing->setExpanded(true);
            if (selected == "#missing")
                selection = missing;
        }
        counts.add(state(new QTreeWidgetItem(missing, {it.key()}), it.key(), true));
    }
    folder(all, {}, counts);
    tree->setCurrentItem(selection);
    tree->verticalScrollBar()->setValue(scroll);
    coverage->setText(QString("Manuscript scanned  %1 files").arg(proportion(screened, total)) +
                      (empty ? QString("    ·    %1 without text").arg(empty) : QString()) +
                      (extras ? QString("    ·    %1 other files in run").arg(extras) : QString()));
}
void ReviewDialog::populateResults() {
    const auto path = filterPath(tree);
    QSignalBlocker guard(results);
    results->clear();
    for (const auto &file : std::as_const(order)) {
        if (!path.isEmpty() && path != file && !file.startsWith(path + "/") &&
            !(path == "#missing" && names.value(file) == file))
            continue;
        const auto entries = scenes.value(file)["findings"].toArray();
        for (const auto entry : entries) {
            const auto f = entry.toObject();
            if (correctOnly->isChecked() && !needsCorrection(f))
                continue;
            auto check = f["check"].toString("Review");
            if (f["uncertain"].toBool())
                check += " (?)";
            auto button = decisions.value(f["decision"].toString());
            QString decision = button                   ? button->text()
                               : f["resolved"].toBool() ? "Previously reviewed"
                                                        : "Open";
            if (f["addressed"].toBool())
                decision = "Correct · resolved";
            auto row = new QTreeWidgetItem(
                results, {names.value(file),
                          QString("%1:%2").arg(f["line"].toInt()).arg(f["column"].toInt()), check,
                          decision, f["quote"].toString()});
            row->setData(0, PathRole, file);
            row->setData(0, FindingRole, f);
            row->setToolTip(0, file.toHtmlEscaped());
        }
    }
    describe();
}
void ReviewDialog::describe() {
    auto item = results->currentItem();
    auto finding = item ? item->data(0, FindingRole).toJsonObject() : QJsonObject{};
    if (item) {
        detail->setText(
            item->data(0, PathRole).toString() + "  ·  " + item->text(1) +
            (finding["uncertain"].toBool() ? "  ·  Uncertain" : "") + "\n" +
            finding["quote"].toString() +
            (finding["reason"].toString().isEmpty() ? "" : "\n" + finding["reason"].toString()));
    } else {
        detail->setText(results->topLevelItemCount() ? "Select a finding to open it in the editor."
                                                     : "No findings match this view.");
    }
    controls();
}
void ReviewDialog::navigate(QTreeWidgetItem *item) {
    if (!item || process)
        return;
    const auto path = item->data(0, PathRole).toString();
    const auto finding = item->data(0, FindingRole).toJsonObject();
    auto editor = browser.preview->source;
    if (path != editor->filename() && !browser.reveal(path))
        return notice->setText("File missing or unreadable. Refresh the project.");
    auto buffer = browser.documents.find(path);
    if (!buffer || editor->filename() != path)
        return;
    const auto quote = finding["quote"].toString();
    const auto start = finding["start_byte"].toInteger(-1), end = finding["end_byte"].toInteger(-1);
    if (revision(buffer->bytes) == scenes.value(path)["revision"].toString()) {
        if (start >= 0 && end > start && editor->selectSourceRange(start, end)) {
            notice->clear();
            return;
        }
        return notice->setText("The report contains an invalid source range.");
    }
    // Search visible text first, even if the author is currently editing raw markup.
    Projection parsed;
    const Projection *map = editor->isFormatted() ? &editor->view() : nullptr;
    if (!map && parsed.parse(buffer->bytes, buffer->registry))
        map = &parsed;
    if (map && !quote.isEmpty()) {
        const auto at = map->text.indexOf(quote);
        if (at >= 0 && map->text.indexOf(quote, at + 1) < 0 &&
            editor->selectSourceRange(map->cells[at].lo, map->cells[at + quote.size() - 1].hi))
            return notice->setText("Relocated by unique quote in edited text.");
    }
    editor->goTo(qBound(1, finding["line"].toInt(), qMax(1, editor->lineCount())));
    notice->setText("Stale finding. Original line only, no unique match.");
}
void ReviewDialog::mark(const QString &action, const QString &decision) {
    auto item = results->currentItem();
    if (!item || process)
        return;
    const auto finding = item->data(0, FindingRole).toJsonObject();
    const auto id = run["id"].toString();
    const auto index = finding["index"].toInt(-1);
    QStringList args{action, id, run["token"].toString(), QString::number(index)};
    if (!decision.isEmpty())
        args << decision;
    request(args, [this, id, index, advance = action == "classify"](QJsonObject) {
        request({"show", id}, [this, index, advance](QJsonObject data) {
            auto before = results->currentItem();
            const bool follow =
                before && before->data(0, FindingRole).toJsonObject()["index"].toInt() == index;
            display(data, true);
            auto current = results->currentItem();
            if (correctOnly->isChecked() && follow) {
                if (current) {
                    results->scrollToItem(current);
                    navigate(current);
                }
                return;
            }
            if (!advance || !current ||
                current->data(0, FindingRole).toJsonObject()["index"].toInt() != index)
                return;
            const int row = results->indexOfTopLevelItem(current);
            const int count = results->topLevelItemCount();
            for (int step = 1; step < count; ++step) {
                auto next = results->topLevelItem((row + step) % count);
                if (!next->data(0, FindingRole).toJsonObject()["resolved"].toBool()) {
                    results->setCurrentItem(next);
                    results->scrollToItem(next);
                    navigate(next);
                    break;
                }
            }
        });
    });
}
void ReviewDialog::confirm(bool deleting) {
    const auto id = run["id"].toString();
    const auto token = run["token"].toString();
    QString prompt = deleting ? QString("Permanently delete this entire run, its findings and "
                                        "review decisions?\n%1\n%2 files in the scan.")
                                    .arg(title(run))
                                    .arg(run["files"].toInt())
                              : QString("Link this saved run to the open book? This replaces any "
                                        "previous project link.\n%1 of %2 files match exactly.")
                                    .arg(run["matching"].toInt())
                                    .arg(run["files"].toInt());
    prompt += "\nRun " + id;
    if (deleting && run["extra_files"].toInt())
        prompt += QString("\nThis also deletes %1 additional entries in the run folder.")
                      .arg(run["extra_files"].toInt());
    QMessageBox box(QMessageBox::Warning,
                    deleting ? "Delete proofreading run" : "Link proofreading run", prompt,
                    QMessageBox::Cancel, this);
    box.setTextFormat(Qt::PlainText);
    auto yes = box.addButton(deleting ? "Delete run" : "Link run",
                             deleting ? QMessageBox::DestructiveRole : QMessageBox::AcceptRole);
    box.setDefaultButton(QMessageBox::Cancel);
    box.exec();
    if (box.clickedButton() == yes)
        request({deleting ? "delete" : "associate", id, token},
                [this](QJsonObject) { listRuns(); });
}
} // namespace rustaaja
