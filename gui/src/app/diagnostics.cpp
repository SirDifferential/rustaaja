#include "app/diagnostics.h"
#include <QApplication>
#include <QClipboard>
#include <QDateTime>
#include <QDesktopServices>
#include <QDialog>
#include <QDir>
#include <QFile>
#include <QFontDatabase>
#include <QLabel>
#include <QListWidget>
#include <QLockFile>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QTimeZone>
#include <QUrl>
#include <QVBoxLayout>
#include <csignal>
#include <unistd.h>

namespace rustaaja {
namespace {
QString directory() {
    QString home = qEnvironmentVariable("XDG_STATE_HOME");
    if (!home.startsWith('/'))
        home = QDir::homePath() + "/.local/state";
    return home + "/rustaaja/crashes";
}

QString binutils(const QString &tool, const QStringList &args) {
    QProcess process;
    QProcessEnvironment env;
    env.insert("LC_ALL", "C");
    env.insert("DEBUGINFOD_URLS", "");
    process.setProcessEnvironment(env);
    process.start("/usr/bin/" + tool, args);
    if (!process.waitForFinished(2000) || process.exitStatus() != QProcess::NormalExit ||
        process.exitCode() != 0)
        return {};
    return QString::fromUtf8(process.readAllStandardOutput());
}

bool matches(const QString &binary, const QString &id) {
    if (id == "unknown" || !QFileInfo(binary).isFile())
        return false;
    static const QRegularExpression buildId("Build ID: ([0-9a-f]+)");
    return buildId.match(binutils("readelf", {"-nW", binary})).captured(1) == id;
}

struct Report {
    QString summary, excerpt;
};

QString cause(int signal) {
    switch (signal) {
    case 0:
        return "Rust panic";
    case SIGILL:
        return "SIGILL";
    case SIGABRT:
        return "SIGABRT";
    case SIGSEGV:
        return "SIGSEGV";
    case SIGBUS:
        return "SIGBUS";
    case SIGFPE:
        return "SIGFPE";
    default:
        return "Unknown signal";
    }
}

Report readReport(const QString &path) {
    // Treat files as untrusted. Never pass report paths to binutils or open
    // them as source files. Only embedded, explicitly listed sources qualify.
    QFile file(path);
    static const QRegularExpression fields(
        R"(^R1 (GUI|CLI) ([0-9.]+) (unknown|[a-fA-F0-9]{1,40}) (unknown|[a-f0-9]{8,64}) (-|[0-9.]+) ([0-9.]+) ([0-9]{1,12}) ([0-9]{1,3}) ([0-9a-f]{1,16}) ([0-9]{1,10}) (-|cli/src/[a-zA-Z0-9_/-]+\.rs)\n\z)");
    if (!file.open(QIODevice::ReadOnly) || file.size() > 640)
        return {};
    const auto match = fields.match(QString::fromLatin1(file.read(641)));
    if (!match.hasMatch())
        return {};
    const bool gui = match.captured(1) == "GUI";
    const QString id = match.captured(4), offset = match.captured(9);
    const auto time = QDateTime::fromSecsSinceEpoch(match.captured(7).toLongLong(), QTimeZone::utc());
    QString text = QString("Rustaaja %1 %2 (%3)\nBuild ID  %4\nLinux %5")
                       .arg(match.captured(1), match.captured(2), match.captured(3), id, match.captured(6));
    if (gui)
        text += "   Qt " + match.captured(5);
    text += "\n" + time.toString(Qt::ISODate) + "   " + cause(match.captured(8).toInt()) + "\n";
    QString source = match.captured(11);
    int line = match.captured(10).toInt();
    const QString name = gui ? "rustaaja" : "rustaaja-cli";
    const QString binary =
        gui ? QCoreApplication::applicationFilePath() : QCoreApplication::applicationDirPath() + "/" + name;
    const QString symbols = QCoreApplication::applicationDirPath() + "/../debug/" + name + ".debug";
    const bool same = matches(binary, id);
    if (offset != "0") {
        text += name + " + 0x" + offset + "\n";
        // An unstripped developer executable can provide its own line table.
        if (same) {
            const QString table = QFileInfo::exists(symbols) ? symbols : binary;
            if (table == binary || matches(table, id)) {
                const QString result = binutils("addr2line", {"-e", table, "0x" + offset});
                static const QRegularExpression location(
                    R"((?:^|/)((?:gui|cli)/src/[a-zA-Z0-9_/-]+\.(?:cpp|h|c|rs)):([0-9]+))");
                auto found = location.match(result);
                source = found.captured(1);
                line = found.captured(2).toInt();
            }
        }
    }
    if (source.isEmpty() || source == "-" || line <= 0)
        return {text + "Source location unavailable", {}};
    text += source + ":" + QString::number(line);
    QFile bundled(":/diagnostics/" + source);
    if (!same || !bundled.open(QIODevice::ReadOnly))
        return {text, {}};
    const auto lines = QString::fromUtf8(bundled.readAll()).split('\n');
    if (line > lines.size())
        return {text, {}};
    QString excerpt;
    for (int i = qMax(1, line - 3); i <= qMin<int>(lines.size(), line + 3); ++i)
        excerpt += QString("%1%2  %3\n").arg(i == line ? "► " : "  ").arg(i, 5).arg(lines[i - 1]);
    return {text, excerpt};
}

[[noreturn]] void triggerCrash() {
    // A synchronous hardware trap points at our own line, unlike raise()
    // which would interrupt libc. Never invoke without explicit confirmation.
    __builtin_trap();
}

class Diagnostics final : public QDialog {
    QLockFile lock{directory() + "/viewer.lock"};
    QListWidget *list = new QListWidget;
    QPlainTextEdit *preview = new QPlainTextEdit;
    QPlainTextEdit *source = new QPlainTextEdit;
    QPushButton *copy = new QPushButton("Copy report");
    QPushButton *review = new QPushButton("Mark reviewed");
    QPushButton *remove = new QPushButton("Delete…");
    bool pendingOnly;

    QString current() const {
        return list->currentItem() ? list->currentItem()->data(Qt::UserRole).toString() : QString();
    }

    void select() {
        auto path = current();
        auto report = path.isEmpty() ? Report{} : readReport(path);
        copy->setEnabled(!report.summary.isEmpty());
        review->setEnabled(path.endsWith(".pending"));
        remove->setEnabled(!path.isEmpty());
        preview->setPlainText(path.isEmpty()             ? "No crash reports."
                              : report.summary.isEmpty() ? "Unreadable or incomplete report."
                                                         : report.summary);
        source->setPlainText(report.excerpt);
        source->setVisible(!report.excerpt.isEmpty());
    }

    void finish(bool discard) {
        const auto path = current();
        if (path.isEmpty())
            return;
        if (discard && QMessageBox::question(this, "Delete report", "Delete this local crash report?",
                                             QMessageBox::Yes | QMessageBox::Cancel,
                                             QMessageBox::Cancel) != QMessageBox::Yes)
            return;
        if (!(discard ? QFile::remove(path) : QFile::rename(path, path.chopped(8) + ".reviewed"))) {
            QMessageBox::warning(this, "Crash diagnostics", "Could not update this report.");
            return;
        }
        delete list->takeItem(list->currentRow());
        if (!list->count() && pendingOnly)
            accept();
        else
            select();
    }

  public:
    Diagnostics(QWidget *parent, bool pending) : QDialog(parent), pendingOnly(pending) {
        setWindowTitle("Crash diagnostics");
        setObjectName("crashDiagnostics");
        lock.setStaleLockTime(0);
        resize(780, 560);
        auto layout = new QVBoxLayout(this);
        layout->addWidget(new QLabel("Reports stay on this computer. Review the text before sharing it."));
        layout->addWidget(list, 1);
        for (auto box : {preview, source}) {
            box->setReadOnly(true);
            box->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
            box->setLineWrapMode(QPlainTextEdit::NoWrap);
            layout->addWidget(box, 2);
        }
        preview->setObjectName("reportText");
        source->setObjectName("sourceExcerpt");
        auto actions = new QHBoxLayout;
        layout->addLayout(actions);
        actions->addWidget(copy);
        auto issue = new QPushButton("Open GitHub issue");
        actions->addWidget(issue);
        actions->addStretch();
        actions->addWidget(remove);
        actions->addWidget(review);
        auto close = new QPushButton(pending ? "Later" : "Close");
        actions->addWidget(close);
        close->setDefault(true);
        connect(list, &QListWidget::currentRowChanged, this, [this] { select(); });
        connect(copy, &QPushButton::clicked, this, [this] {
            auto text = preview->toPlainText();
            const auto excerpt = source->toPlainText();
            if (!excerpt.isEmpty())
                text += "\n\n```\n" + excerpt + "```";
            QApplication::clipboard()->setText(text);
        });
        connect(issue, &QPushButton::clicked, this, [] {
            QDesktopServices::openUrl(
                QUrl("https://github.com/SirDifferential/rustaaja/issues/new?template=crash.md"));
        });
        connect(close, &QPushButton::clicked, this, &QDialog::reject);
        connect(review, &QPushButton::clicked, this, [this] { finish(false); });
        connect(remove, &QPushButton::clicked, this, [this] { finish(true); });
        if (!pending) {
            auto test = new QPushButton("Trigger test crash…");
            test->setAutoDefault(false);
            layout->addWidget(test, 0, Qt::AlignLeft);
            connect(test, &QPushButton::clicked, this, [this] {
                if (QMessageBox::warning(this, "Trigger test crash",
                                         "Rustaaja will crash immediately. Unsaved changes in this window "
                                         "will be lost. Continue?",
                                         QMessageBox::Yes | QMessageBox::Cancel,
                                         QMessageBox::Cancel) == QMessageBox::Yes)
                    triggerCrash();
            });
        }
    }

    void present() {
        const QFileInfo dir(directory());
        if (dir.isSymLink() || !dir.isDir() || dir.ownerId() != geteuid() ||
            dir.permissions() & (QFile::ReadGroup | QFile::WriteGroup | QFile::ExeGroup | QFile::ReadOther |
                                 QFile::WriteOther | QFile::ExeOther) ||
            !lock.tryLock()) {
            if (!pendingOnly)
                QMessageBox::warning(parentWidget(), "Crash diagnostics",
                                     "The private reports folder is unavailable or open in another window.");
            return;
        }
        static const QRegularExpression name(R"(^[0-9]+-[0-9]+-[0-9]+\.(pending|reviewed)$)");
        for (const auto &info : QDir(directory()).entryInfoList(QDir::Files | QDir::NoSymLinks, QDir::Time)) {
            if (!name.match(info.fileName()).hasMatch() || (pendingOnly && info.suffix() != "pending"))
                continue;
            const auto time = info.lastModified().toString("yyyy-MM-dd hh:mm:ss");
            auto item = new QListWidgetItem(time + "   " + info.suffix(), list);
            item->setData(Qt::UserRole, info.absoluteFilePath());
        }
        if (!list->count() && pendingOnly)
            return;
        list->setCurrentRow(0);
        if (!list->count())
            select();
        exec();
    }
};
} // namespace
void diagnostics(QWidget *owner, bool pendingOnly) {
    Diagnostics dialog(owner, pendingOnly);
    dialog.present();
}
} // namespace rustaaja
