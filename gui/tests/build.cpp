#include "app/build.h"
#include "app/browser.h"
#include "app/window.h"
#include <QCheckBox>
#include <QComboBox>
#include <QJsonArray>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTreeWidget>
#include <QtTest>
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
using namespace rustaaja;
namespace {
const QString a = "manuscript/p/c/a.txt", b = "manuscript/p/c/b.txt",
              off = "manuscript/p/c/off.txt";
void put(QString path, QByteArray bytes) {
    QVERIFY(QDir().mkpath(QFileInfo(path).path()));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    QCOMPARE(file.write(bytes), bytes.size());
}
QByteArray read(QString path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray{};
}
QByteArray unzip(QString path, QString glob) {
    QProcess process;
    process.start("unzip", {"-p", path, glob});
    if (!process.waitForFinished() || process.exitCode())
        return {};
    return process.readAllStandardOutput();
}
struct Fixture {
    QTemporaryDir d;
    QString root = d.filePath("author Ω"), out = d.filePath("Review copy.odt");
    QString path(QString name) const { return root + "/" + name; }
    Window w;
    BuildDialog *dialog = nullptr;
    QTreeWidget *selection = nullptr, *issues = nullptr;
    QTreeWidgetItem *part = nullptr, *chapter = nullptr;
    RawEdit *editor = nullptr;
    QLabel *status = nullptr;
    explicit Fixture(QString cli = REAL_CLI) : w(cli) {}
    void start(QByteArray text = "First prose") {
        put(path("book.toml"),
            "schema_version=1\n[book]\ntitle='The title'\nauthor='Writer'\nlanguage='en'");
        put(path("markup.toml"), "[tags.emphasis]\nkind='inline'");
        put(path("structure.toml"),
            "[[parts]]\ndirectory='p'\ntitle='Part'\n[[parts.chapters]]\ndirectory='c'\nscenes=['a."
            "txt',{file='off.txt',enabled=false},'b.txt']\n[[backmatter]]\ndirectory='end'\ntitle='"
            "Notes'\nscenes=['end.txt']");
        put(path(a), text);
        put(path(b), "Second passage here");
        put(path(off), "[invalid]");
        put(path("manuscript/p/c/loose.txt"), "Ignored");
        put(path("dedication.txt"), "Dedicated to readers");
        put(path("backmatter/end/end.txt"), "Final notes");
        put(path("export-profiles/odt.toml"), "target='odt'\n[styles.emphasis]\nitalic=true");
        put(path("export-profiles/critique.toml"), "target='odt'\n[styles.emphasis]\nitalic=true");
        put(path("export-profiles/digital.toml"), "target='epub'\n[styles.emphasis]\nitalic=true\n["
                                                  "cover]\nimage='assets/images/cover.png'");
        put(path("export-profiles/print.toml"), "target='pdf'");
        QVERIFY(QDir().mkpath(path("assets/images")));
        QImage art(80, 140, QImage::Format_RGB32);
        art.fill(Qt::red);
        QVERIFY(art.save(path("assets/images/cover.png")));
        put(out, "original");
        put(path("scenario"), "ok");
        QVERIFY(w.openProject(root));
        w.show();
        QTRY_VERIFY(!w.findChild<CliClient *>()->busy());
        editor = w.findChild<RawEdit *>();
        QVERIFY(editor);
        for (auto action : w.findChildren<QAction *>())
            if (action->text() == "&Build…")
                action->trigger();
        dialog = w.findChild<BuildDialog *>();
        QVERIFY(dialog);
        selection = dialog->findChild<QTreeWidget *>("buildSelection");
        issues = dialog->findChild<QTreeWidget *>("diagnostics");
        status = dialog->findChild<QLabel *>("buildStatus");
        part = selection->topLevelItem(0);
        QVERIFY(part);
        chapter = part->child(0);
        QVERIFY(chapter);
        dialog->findChild<QComboBox *>("target")->setCurrentText("ODT");
    }
    QModelIndex index(QString name) {
        auto model = w.findChild<QTreeView *>("projectTree")->model();
        return model
            ->match(model->index(0, 0), Browser::Path, name, 1,
                    Qt::MatchRecursive | Qt::MatchExactly)
            .value(0);
    }
    int state(QString name) { return index(name).data(Browser::Diagnostic).toInt(); }
    QString log() { return dialog->findChild<QPlainTextEdit *>()->toPlainText(); }
    QStringList args() {
        return QJsonDocument::fromJson(read(path("arguments"))).toVariant().toStringList();
    }
};
} // namespace
class BuildTest : public QObject {
    Q_OBJECT
  private slots:
    void selection() {
        Fixture f(FAKE_CLI);
        f.start();
        auto profile = f.dialog->findChild<QComboBox *>("profile");
        QCOMPARE(profile->count(), 2);
        QCOMPARE(profile->currentText(), "odt");
        QCOMPARE(f.chapter->childCount(), 2);
        QCOMPARE(f.part->checkState(0), Qt::Checked);
        auto total = f.dialog->findChild<QLabel *>("buildTotals");
        QTRY_VERIFY(total->text().contains("5 narrative words"));
        QVERIFY(total->text().contains("Back matter · 2"));
        QVERIFY(total->text().contains("Dedication · 3"));
        auto manifest = read(f.path("structure.toml"));
        f.chapter->child(1)->setCheckState(0, Qt::Unchecked);
        QCOMPARE(f.part->checkState(0), Qt::PartiallyChecked);
        QVERIFY(total->text().contains("2 narrative words"));
        QVERIFY(!total->text().contains("Dedication"));
        f.part->setCheckState(0, Qt::Unchecked);
        f.dialog->submit(true, f.out);
        QVERIFY(f.status->text().contains("at least"));
        f.chapter->setCheckState(0, Qt::Checked);
        f.dialog->findChild<QCheckBox *>("forcePartial")->setChecked(true);
        put(f.path("scenario"), "partial");
        put(f.path("build/odt.odt"), "selected");
        f.dialog->submit(true, f.out);
        QTRY_VERIFY(!f.editor->isReadOnly());
        QCOMPARE(read(f.out), "selected");
        QCOMPARE(f.args().mid(4), QStringList({"build", "odt", "--export-profile", "odt", "--scene",
                                               a, "--scene", b}));
        f.dialog->findChild<QCheckBox *>("forcePartial")->setChecked(false);
        put(f.path("scenario"), "ok");
        f.dialog->submit(true, f.out);
        QTRY_VERIFY(!f.editor->isReadOnly());
        QCOMPARE(f.args().mid(4), QStringList({"build", "odt", "--export-profile", "odt"}));
        QCOMPARE(read(f.path("structure.toml")), manifest);
    }
    void validationScope() {
        Fixture f(FAKE_CLI);
        f.start();
        f.dialog->findChild<QCheckBox *>("allProfiles")->setChecked(true);
        f.dialog->findChild<QCheckBox *>("strict")->setChecked(true);
        f.dialog->submit(false);
        QTRY_VERIFY(!f.editor->isReadOnly());
        QCOMPARE(f.args().mid(4), QStringList({"validate", "--all-export-profiles", "--strict"}));
        QCOMPARE(f.state("manuscript/p"), int(Browser::Passed));
        put(f.path("assets/images/cover.png"), "changed");
        QTRY_VERIFY(f.status->text().contains("stale"));
        QVERIFY(f.state(a) != int(Browser::Passed));
    }
    void failure() {
        Fixture f(FAKE_CLI);
        f.start();
        put(f.path("build/odt.odt"), "output");
        for (auto failure : {"lateError", "wrongExit", "crash", "malformed", "noTerminal",
                             "profile", "absolute", "missingArtifact"}) {
            put(f.path("scenario"), failure);
            f.dialog->submit(true, f.out);
            QVERIFY(f.editor->isReadOnly());
            QTRY_VERIFY(!f.editor->isReadOnly());
            QCOMPARE(read(f.out), "original");
            QVERIFY(!f.status->text().contains("Saved"));
        }
    }
    void cancelAndStale() {
        Fixture f(FAKE_CLI);
        f.start();
        put(f.path("scenario"), "sleep");
        f.dialog->submit(true, f.out);
        QTRY_VERIFY(QFile::exists(f.path("ready")));
        QVERIFY(f.editor->isReadOnly());
        QVERIFY(!f.editor->replace("forbidden"));
        QTest::keyClick(f.dialog, Qt::Key_Escape);
        QTRY_VERIFY(!f.editor->isReadOnly());
        QCOMPARE(read(f.out), "original");
        QVERIFY(f.status->text().contains("Cancelled"));
        f.dialog->submit(true, f.out);
        put(f.path(b), "Changed");
        QTRY_VERIFY(!f.editor->isReadOnly());
        QVERIFY(f.status->text().contains("stale"));
        QCOMPARE(read(f.out), "original");
    }
    void compilerLock() {
        Fixture f;
        f.start();
        auto build = f.path("build");
        QVERIFY(QDir().mkpath(build));
        int fd = ::open(QFile::encodeName(build), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
        QVERIFY(fd >= 0);
        auto release = qScopeGuard([&] { ::close(fd); });
        QCOMPARE(::flock(fd, LOCK_EX | LOCK_NB), 0);
        f.dialog->submit(true, f.out);
        QTRY_VERIFY(!f.editor->isReadOnly());
        QVERIFY2(f.log().contains("build directory is locked"), qPrintable(f.log()));
        QCOMPARE(read(f.out), "original");
        QVERIFY(!QFile::exists(f.path("build/odt.odt")));
        QCOMPARE(::flock(fd, LOCK_UN), 0);
        f.dialog->submit(true, f.out);
        QTRY_VERIFY_WITH_TIMEOUT(!f.editor->isReadOnly(), 20000);
        QVERIFY2(f.status->text().startsWith("Saved"), qPrintable(f.log()));
        QCOMPARE(read(f.out), read(f.path("build/odt.odt")));
    }
    void delivery() {
        Fixture f;
        auto file = f.path("build/normal.odt");
        put(file, "new");
        put(f.out, "old");
        OutputFile src, dest;
        QCOMPARE(Delivery::published(f.root, "build/normal.odt", "odt", src), QString());
        for (QString path :
             QStringList{"relative.odt", f.path("build/name.odt"), f.path("manuscript/temp.odt"),
                         f.path("assets/file.odt"), f.path("../test.odt"), f.path("wrong.pdf")})
            QVERIFY(!Delivery::choose(f.root, path, "odt", dest).isEmpty());
        QVERIFY(QFile::link(f.out, f.d.filePath("link.odt")));
        QVERIFY(!Delivery::choose(f.root, f.d.filePath("link.odt"), "odt", dest).isEmpty());
        QCOMPARE(Delivery::choose(f.root, f.out, "odt", dest), QString());
        Delivery first(src, dest);
        QCOMPARE(first.stage(), QString());
        put(file, "changed");
        QVERIFY(!first.commit().isEmpty());
        QCOMPARE(read(f.out), "old");
        QCOMPARE(Delivery::published(f.root, "build/normal.odt", "odt", src), QString());
        Delivery second(src, dest);
        QCOMPARE(second.stage(), QString());
        put(f.out, "mine");
        QVERIFY(!second.commit().isEmpty());
        QCOMPARE(read(f.out), "mine");
        QCOMPARE(Delivery::choose(f.root, f.out, "odt", dest), QString());
        Delivery cancelled(src, dest);
        QCOMPARE(cancelled.stage(), QString());
        cancelled.cancelled = true;
        QVERIFY(!cancelled.commit().isEmpty());
        QCOMPARE(read(f.out), "mine");
        Delivery retry(src, dest);
        QCOMPARE(retry.stage(), QString());
        QCOMPARE(retry.commit(), QString());
        QCOMPARE(read(f.out), "changed");
    }
    void diagnostics() {
        Fixture f;
        f.start("🌊 [emphasis] [/emphasis]");
        f.dialog->submit(false);
        QTRY_VERIFY(!f.editor->isReadOnly());
        QVERIFY2(f.status->text().contains("passed"), qPrintable(f.log()));
        QCOMPARE(f.state(a), int(Browser::Warning));
        QCOMPARE(f.state(b), int(Browser::Passed));
        QCOMPARE(f.state(off), int(Browser::Inactive));
        QCOMPARE(f.state("manuscript/p"), int(Browser::Warning));
        f.dialog->findChild<QCheckBox *>("strict")->setChecked(true);
        QCOMPARE(f.state(b), int(Browser::Unknown));
        f.dialog->submit(false);
        QTRY_VERIFY(!f.editor->isReadOnly());
        QCOMPARE(f.state(a), int(Browser::Warning));
        QCOMPARE(f.state(b), int(Browser::Unknown));
        auto rows = f.issues->findItems("W0202", Qt::MatchContains, 1);
        QCOMPARE(rows.size(), 1);
        f.issues->itemDoubleClicked(rows.first(), 1);
        QVERIFY(!f.dialog->isVisible());
        QCOMPARE(f.editor->textCursor().selectedText(), "[emphasis]");
        f.editor->insertPlainText("test");
        QCOMPARE(f.state(a), int(Browser::Unknown));
    }
    void partial() {
        Fixture f;
        f.start();
        f.dialog->hide();
        QVERIFY(f.editor->replace("Unsaved "));
        f.dialog->present();
        auto total = f.dialog->findChild<QLabel *>("buildTotals");
        QTRY_VERIFY(total->text().contains("6 narrative words"));
        f.part = f.selection->topLevelItem(0);
        f.part->child(0)->child(1)->setCheckState(0, Qt::Unchecked);
        f.dialog->findChild<QComboBox *>("profile")->setCurrentText("critique");
        f.dialog->submit(true, f.out);
        QVERIFY(f.editor->isReadOnly());
        QTRY_VERIFY_WITH_TIMEOUT(!f.editor->isReadOnly(), 20000);
        QVERIFY2(f.status->text().startsWith("Saved"), qPrintable(f.log() + f.status->text()));
        QCOMPARE(read(f.path(a)), "Unsaved First prose");
        auto text = unzip(f.out, "content.xml");
        QVERIFY(text.contains("Unsaved First prose"));
        QVERIFY(!text.contains("Second passage") && !text.contains("Final notes") &&
                !text.contains("Dedicated to readers"));
        auto before = read(f.out);
        put(f.path(b), "[bad]");
        f.dialog->submit(true, f.out);
        QTRY_VERIFY(!f.editor->isReadOnly());
        QCOMPARE(f.state(b), int(Browser::Error));
        QCOMPARE(f.state("manuscript"), int(Browser::Error));
        QCOMPARE(f.state(a), int(Browser::Unknown));
        QCOMPARE(read(f.out), before);
    }
    void epub() {
        Fixture f;
        f.start();
        f.dialog->findChild<QComboBox *>("target")->setCurrentText("EPUB");
        f.chapter->child(1)->setCheckState(0, Qt::Unchecked);
        auto output = f.d.filePath("book.epub");
        f.dialog->submit(true, output);
        QTRY_VERIFY_WITH_TIMEOUT(!f.editor->isReadOnly(), 30000);
        QVERIFY2(f.status->text().startsWith("Saved"), qPrintable(f.log() + f.status->text()));
        auto xml = unzip(output, "*.xhtml");
        QVERIFY(xml.contains("First prose"));
        QVERIFY(!xml.contains("Second passage") && !xml.contains("Final notes") &&
                !xml.contains("Dedicated to readers"));
        QVERIFY(!unzip(output, "*.opf").contains("cover-image"));
        f.part->setCheckState(0, Qt::Checked);
        f.dialog->submit(true, output);
        QTRY_VERIFY_WITH_TIMEOUT(!f.editor->isReadOnly(), 30000);
        QVERIFY2(f.status->text().startsWith("Saved"), qPrintable(f.log() + f.status->text()));
        xml = unzip(output, "*.xhtml");
        QVERIFY(xml.contains("Second passage") && xml.contains("Final notes") &&
                xml.contains("Dedicated to readers"));
        QVERIFY(unzip(output, "*.opf").contains("cover-image"));
    }
};
int main(int argc, char **argv) {
    QTemporaryDir profile;
    qputenv("XDG_CONFIG_HOME", profile.path().toUtf8());
    if (!qEnvironmentVariableIsSet("QT_QPA_PLATFORM"))
        qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    app.setOrganizationName("rustaaja");
    app.setApplicationName("rustaaja");
    BuildTest suite;
    return QTest::qExec(&suite, argc, argv);
}
#include "build.moc"
