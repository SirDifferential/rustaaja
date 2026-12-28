#include "app/diagnostics.h"
#include "crash.h"
#include "version.h"
#include <QApplication>
#include <QClipboard>
#include <QDesktopServices>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QtTest>

namespace {
QPushButton *button(const QString &label) {
    for (auto *b : QApplication::activeModalWidget()->findChildren<QPushButton *>())
        if (b->text().startsWith(label))
            return b;
    return nullptr;
}

void crashFromButton() {
    QTimer::singleShot(0, [] {
        QTimer::singleShot(0, [] {
            auto box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
            if (box && box->defaultButton() == box->button(QMessageBox::Cancel))
                box->button(QMessageBox::Yes)->click();
            else
                std::exit(2);
        });
        if (auto *trigger = button("Trigger test crash"))
            trigger->click();
        else
            std::exit(3);
    });
    rustaaja::diagnostics(nullptr);
}
} // namespace

class DiagnosticTest : public QObject {
    Q_OBJECT
    QUrl opened;

  public slots:
    void intercept(const QUrl &url) { opened = url; }

  private slots:
    void captureAndReview() {
        QTemporaryDir state;
        QVERIFY(state.isValid());
        qputenv("XDG_STATE_HOME", state.path().toUtf8());
        qputenv("PRIVATE_TEST_DATA", "do-not-export");
        QProcess child;
        child.setWorkingDirectory(state.path());
        child.start(QCoreApplication::applicationFilePath(), {"simulate", "private-argument"});
        QVERIFY(child.waitForFinished(6000));
        QCOMPARE(child.exitStatus(), QProcess::CrashExit);
        QDir reports(state.filePath("rustaaja/crashes"));
        const auto entries = reports.entryList({"*.pending"}, QDir::Files);
        QCOMPARE(entries.size(), 1);
        QFile raw(reports.filePath(entries.first()));
        QVERIFY(raw.open(QIODevice::ReadOnly));
        auto bytes = raw.readAll();
        raw.close();
        QVERIFY(bytes.startsWith("R1 GUI "));
        QVERIFY(!bytes.contains("do-not-export") && !bytes.contains("private-argument"));
        QVERIFY(!bytes.contains(state.path().toUtf8()));
        QVERIFY(QDir(state.path()).entryList(QDir::Files).isEmpty());

        QDesktopServices::setUrlHandler("https", this, "intercept");
        QTimer::singleShot(0, this, [this, &state] {
            auto *dialog = QApplication::activeModalWidget();
            QTimer::singleShot(2000, dialog, &QWidget::close);
            const auto report = dialog->findChild<QPlainTextEdit *>("reportText")->toPlainText();
            const auto source = dialog->findChild<QPlainTextEdit *>("sourceExcerpt")->toPlainText();
#if defined(__x86_64__) || defined(__aarch64__)
            QVERIFY2(report.contains("gui/src/app/diagnostics.cpp:"), qPrintable(report));
            QVERIFY(source.contains("__builtin_trap();"));
#endif
            QVERIFY(!report.contains(state.path()));
            button("Copy report")->click();
            if (!source.isEmpty())
                QVERIFY(source.endsWith('\n'));
            QCOMPARE(QApplication::clipboard()->text(),
                     source.isEmpty() ? report : report + "\n\n```\n" + source + "```");
            button("Open GitHub issue")->click();
            QCOMPARE(opened,
                     QUrl("https://github.com/SirDifferential/rustaaja/issues/new?template=crash.md"));
            button("Later")->click();
        });
        rustaaja::diagnostics(nullptr, true);
        QDesktopServices::unsetUrlHandler("https");
        QVERIFY(!opened.isEmpty());
        QVERIFY(raw.exists());

        // Simulate reopening after a different release has been installed.
        auto fields = bytes.split(' ');
        fields[4] = QByteArray(40, '0');
        QVERIFY(raw.open(QIODevice::WriteOnly | QIODevice::Truncate));
        raw.write(fields.join(' '));
        raw.close();
        QTimer::singleShot(0, [] {
            auto dialog = QApplication::activeModalWidget();
            QTimer::singleShot(2000, dialog, &QWidget::close);
            auto text = dialog->findChild<QPlainTextEdit *>("reportText")->toPlainText();
            QVERIFY(text.contains("Source location unavailable"));
            QVERIFY(dialog->findChild<QPlainTextEdit *>("sourceExcerpt")->isHidden());
            button("Copy report")->click();
            QCOMPARE(QApplication::clipboard()->text(), text);
            button("Mark reviewed")->click();
        });
        rustaaja::diagnostics(nullptr, true);
        QVERIFY(!raw.exists());
        QCOMPARE(reports.entryList({"*.reviewed"}, QDir::Files).size(), 1);
        rustaaja::diagnostics(nullptr, true);
    }
};

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    if (app.arguments().contains("simulate")) {
        crash_install(rustaaja::version, rustaaja::revision, qVersion());
        crashFromButton();
        return 1;
    }
    DiagnosticTest suite;
    return QTest::qExec(&suite, argc, argv);
}
#include "diagnostics.moc"
