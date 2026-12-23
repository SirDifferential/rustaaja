#include "app/window.h"
#include "app/browser.h"
#include "version.h"
#include <QDialogButtonBox>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenuBar>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QSpinBox>
#include <QSplitter>
#include <QStatusBar>
#include <QTabWidget>
#include <QTextEdit>
#include <QtTest>
using namespace rustaaja;
namespace {
void project(const QString &path) {
    QVERIFY(QDir().mkpath(path));
    for (auto name : {"book.toml", "structure.toml"}) {
        QFile f(QDir(path).filePath(name));
        QVERIFY(f.open(QIODevice::WriteOnly));
        QVERIFY(f.write("broken = [") > 0);
    }
}
QAction *action(Window &window, QString text) {
    for (auto menu : window.findChildren<QMenu *>())
        for (auto item : menu->actions())
            if (item->text().remove('&').startsWith(text))
                return item;
    return nullptr;
}
bool contains(Window &window, QString text) {
    for (auto l : window.findChildren<QLabel *>())
        if (l->text().contains(text))
            return true;
    return false;
}
} // namespace
class ShellTest : public QObject {
    Q_OBJECT
  private slots:
    void init() {
        QSettings store;
        store.clear();
        QVERIFY(Settings::clearRecent());
        store.sync();
    }
    void settings() {
        QString warning;
        Settings s = Settings::load(warning);
        QCOMPARE(s.autosave, 120);
        QCOMPARE(s.undo, 10000);
        QCOMPARE(s.budget, 256);
        QCOMPARE(s.theme().page, QColor(Qt::black));
        QCOMPARE(s.theme().ink, QColor("#90c890"));
        QCOMPARE(s.family, "Sitka Text");
        QVERIFY(!s.font().family().isEmpty());
        auto old = s;
        s.cli = REAL_CLI;
        s.undo = 15;
        s.justify = true;
        QVERIFY(s.saveChanges(old));
        auto other = old;
        other.amber = true;
        other.wrap = false;
        QVERIFY(other.saveChanges(old));
        QSettings().setValue("preferences/autosave", -1);
        auto loaded = Settings::load(warning);
        QCOMPARE(loaded.autosave, 120);
        QCOMPARE(loaded.undo, 15);
        QCOMPARE(loaded.cli, REAL_CLI);
        QVERIFY(loaded.justify && !loaded.wrap && loaded.amber);
        QVERIFY(!warning.isEmpty());
    }
    void ownership() {
        QTemporaryDir d;
        auto path = d.filePath("book");
        project(path);
        auto alias = d.filePath("alias");
        QVERIFY(QFile::link(path, alias));
        QString error;
        QCOMPARE(Session::resolve(alias, false, error), path);
        Session first, second;
        QSignalSpy activation(&first, &Session::activationRequested);
        QCOMPARE(first.claim(path), Session::Owned);
        QCOMPARE(second.claim(Session::resolve(alias, false, error)), Session::Duplicate);
        QTRY_COMPARE(activation.count(), 1);
        first.release();
        QCOMPARE(second.claim(path), Session::Owned);
        QVERIFY(QFile::remove(path + "/book.toml"));
        QVERIFY(QFile::link(path + "/structure.toml", path + "/book.toml"));
        QVERIFY(Session::resolve(path, false, error).isEmpty());
        QVERIFY(!error.isEmpty());
    }
    void newProjectDialog_data() {
        QTest::addColumn<bool>("existing");
        QTest::addColumn<bool>("cancel");
        QTest::newRow("new folder") << false << false;
        QTest::newRow("empty folder") << true << false;
        QTest::newRow("cancel") << false << true;
    }
    void newProjectDialog() {
        QFETCH(bool, existing);
        QFETCH(bool, cancel);
        QTemporaryDir d;
        auto path = d.filePath("New book Ω");
        if (existing) {
            QVERIFY(QDir().mkdir(path));
            // Simulate a previous book at the same path with its configuration open.
            auto key = "browser/" +
                       QCryptographicHash::hash(path.toUtf8(), QCryptographicHash::Sha256).toHex();
            QSettings store;
            store.beginGroup(key);
            store.setValue("expanded", QStringList{});
            store.setValue("file", "book.toml");
        }
        Window w(REAL_CLI);
        w.show();
        bool inspected = false;
        QTimer::singleShot(0, &w, [&] {
            auto dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            if (!dialog)
                return;
            auto edit = dialog->findChild<QLineEdit *>();
            auto buttons = dialog->findChild<QDialogButtonBox *>();
            auto submit = buttons ? buttons->button(QDialogButtonBox::Ok) : nullptr;
            if (edit && submit) {
                edit->setText("   ");
                inspected = !submit->isEnabled();
                edit->setText(existing ? path + "/" : path);
                inspected = inspected && submit->isEnabled();
                QTest::keyClick(edit, cancel ? Qt::Key_Escape : Qt::Key_Return);
            }
            if (dialog->isVisible()) {
                inspected = false;
                dialog->reject();
            }
        });
        action(w, "New project")->trigger();
        QVERIFY(inspected);
        if (cancel) {
            QVERIFY(!QFileInfo::exists(path));
            QVERIFY(Settings::recent().isEmpty());
            return;
        }
        QTRY_VERIFY_WITH_TIMEOUT(contains(w, "registered scenes enabled"), 10000);
        QVERIFY(QFileInfo::exists(path + "/book.toml"));
        auto editor = w.findChild<RawEdit *>();
        QVERIFY(editor);
        QCOMPARE(editor->filename(), "manuscript/part-one/chapter-one/scene-one.txt");
        auto tree = w.findChild<QTreeView *>();
        QVERIFY(tree);
        QCOMPARE(tree->currentIndex().data(Browser::Path).toString(), editor->filename());
        QVERIFY(editor->isVisible());
        QVERIFY(!editor->isReadOnly());
        QCOMPARE(w.windowTitle(), path + " — rustaaja");
        QCOMPARE(w.focusWidget(), editor);
        QTest::keyClicks(w.focusWidget(), "Once");
        QCOMPARE(editor->toPlainText(), "Once");
        QCOMPARE(w.windowTitle(), path + " — rustaaja*");
    }
    void window() {
        QTemporaryDir d;
        auto path = d.filePath("my book Ω");
        Window w(REAL_CLI);
        w.show();
        QCOMPARE(w.windowTitle(), "rustaaja");
        QVERIFY(!w.windowFlags().testFlag(Qt::FramelessWindowHint));
        for (auto text : {"New project", "Open project", "Recent projects", "Options", "Quit",
                          "About rustaaja"})
            QVERIFY2(action(w, text), text);
        QVERIFY(w.openProject(path, true));
        QTRY_VERIFY_WITH_TIMEOUT(contains(w, "registered scenes enabled"), 10000);
        QCOMPARE(w.windowTitle(), path + " — rustaaja");
        w.setDirty(true);
        QCOMPARE(w.windowTitle(), path + " — rustaaja*");
        w.setDirty(false);
        QCOMPARE(w.windowTitle(), path + " — rustaaja");
        QVERIFY(Settings::remember(path));
        QCOMPARE(Settings::recent(), QStringList{path});
        auto file = path + "/book.toml";
        QFile book(file);
        QVERIFY(book.open(QIODevice::ReadOnly));
        auto original = book.readAll();
        book.close();
        action(w, "Clear recent projects")->trigger();
        QVERIFY(Settings::recent().isEmpty());
        QVERIFY(book.open(QIODevice::ReadOnly));
        QCOMPARE(book.readAll(), original);
        auto split = w.findChild<QSplitter *>();
        split->setSizes({268, 500});
        auto state = split->saveState();
        action(w, "Quit")->trigger();
        QVERIFY(!w.isVisible());
        QCOMPARE(QSettings().value("window/split").toByteArray(), state);
        QVERIFY(!QSettings().value("window/geometry").toByteArray().isEmpty());
        Window restored;
        QCOMPARE(restored.findChild<QSplitter *>()->saveState(), state);
    }
    void dialog() {
        Window w;
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        const bool active = w.isActiveWindow();
        qInfo() << "Options via keyboard shortcut:" << active;
        bool inspected = false;
        QTimer::singleShot(50, &w, [&] {
            auto dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            if (!dialog)
                return;
            dialog->findChild<QTabWidget *>()->setCurrentIndex(1);
            auto sample = dialog->findChild<QTextEdit *>();
            inspected = sample && sample->isReadOnly() && sample->isVisible();
            dialog->findChildren<QSpinBox *>().first()->setValue(234);
            auto buttons = dialog->findChild<QDialogButtonBox *>();
            QTest::mouseClick(buttons->button(QDialogButtonBox::Ok), Qt::LeftButton);
        });
        if (active)
            QTest::keyClick(&w, Qt::Key_Comma, Qt::ControlModifier);
        else
            action(w, "Options")->trigger();
        QVERIFY(inspected);
        QString warning;
        QCOMPARE(Settings::load(warning).autosave, 234);
        QString about;
        QTimer::singleShot(50, &w, [&] {
            auto box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
            if (box) {
                about = box->text();
                QTest::keyClick(box, Qt::Key_Escape);
            }
        });
        action(w, "About rustaaja")->trigger();
        QVERIFY(about.contains(version) && about.contains(revision));
        QVERIFY(about.contains(QSysInfo::prettyProductName()) && about.contains("license"));
    }
    void cancelCreation() {
        QTemporaryDir d;
        auto path = d.filePath("new");
        Window w(REAL_CLI);
        QVERIFY(w.openProject(path, true));
        QVERIFY(!w.close());
        for (auto button : w.findChildren<QPushButton *>())
            if (button->text() == "Cancel")
                button->click();
        QTRY_VERIFY(contains(w, "CREATION CANCELLED"));
        QVERIFY(!QFileInfo::exists(path));
        Session again;
        QCOMPARE(again.claim(path), Session::Owned);
    }
    void initFailure() {
        QTemporaryDir d;
        project(d.path());
        Window w(REAL_CLI);
        QVERIFY(w.openProject(d.path(), true));
        QTRY_VERIFY(contains(w, "CREATION FAILED"));
        QVERIFY(w.openProject(d.path()));
        QTRY_VERIFY(action(w, "Options")->isEnabled());
        QCOMPARE(w.windowTitle(), d.path() + " — rustaaja");
        QVERIFY(!contains(w, "registered scenes enabled"));
    }
    void repair() {
        QTemporaryDir d;
        project(d.path());
        Window w(d.filePath("missing"));
        QVERIFY(w.openProject(d.path()));
        QTRY_VERIFY(contains(w, "Cannot find rustaaja-cli"));
        QCOMPARE(w.windowTitle(), d.path() + " — rustaaja");
        QVERIFY(!w.openProject(d.path()));
        QVERIFY(w.statusBar()->currentMessage().contains("already open"));
    }
    void independent() {
        QTemporaryDir d;
        auto a = d.filePath("one");
        auto b = d.filePath("two");
        auto alias = d.filePath("alias");
        project(a);
        project(b);
        QVERIFY(QFile::link(a, alias));
        QProcess first, second, duplicate;
        auto launch = [](QProcess &p, QString path) {
            p.start(DESKTOP, {"--cli", REAL_CLI, path});
            QVERIFY(p.waitForStarted());
        };
        launch(first, a);
        launch(second, b);
        QTRY_COMPARE_WITH_TIMEOUT(Settings::recent().size(), 2, 7000);
        QVERIFY(first.processId() != second.processId());
        QVERIFY(Settings::recent().contains(a) && Settings::recent().contains(b));
        launch(duplicate, alias);
        QVERIFY(duplicate.waitForFinished(4000));
        QCOMPARE(duplicate.exitCode(), 1);
        QVERIFY(duplicate.readAllStandardError().contains("already open"));
        QByteArray log;
        QTRY_VERIFY((first.waitForReadyRead(50), log += first.readAllStandardError(),
                     log.contains("already open here")));
        first.kill();
        QVERIFY(first.waitForFinished());
        Session recovered;
        QCOMPARE(recovered.claim(a), Session::Owned);
        QVERIFY(Session::activate(b));
        QCOMPARE(second.state(), QProcess::Running);
        second.terminate();
        QVERIFY(second.waitForFinished());
    }
};
int main(int argc, char **argv) {
    QTemporaryDir profile;
    if (!profile.isValid())
        return 2;
    qputenv("XDG_CONFIG_HOME", profile.path().toUtf8());
    if (!qEnvironmentVariableIsSet("QT_QPA_PLATFORM"))
        qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    app.setOrganizationName("rustaaja");
    app.setApplicationName("rustaaja");
    app.setStyle("Fusion");
    ShellTest suite;
    return QTest::qExec(&suite, argc, argv);
}
#include "window.moc"
