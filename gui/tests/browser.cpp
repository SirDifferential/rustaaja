#include "app/browser.h"
#include "app/window.h"
#include <QFutureWatcher>
#include <QLabel>
#include <QScrollBar>
#include <QSettings>
#include <QSplitter>
#include <QStackedWidget>
#include <QTabWidget>
#include <QTextEdit>
#include <QToolButton>
#include <QtTest>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
using namespace rustaaja;
namespace {
const QString chapter = "manuscript/z/ch/";
const QByteArray manifest = R"(
[[parts]]
directory="z"
title="First"
[[parts.chapters]]
directory="ch"
title="A Beginning"
numbered=true
scenes=["z.txt",{file="é.txt",enabled=false},"b.txt"]
[[parts.chapters]]
directory="named"
title="Bridge"
scenes=["intro.txt"]
[[parts]]
directory="a"
title="Second"
enabled=false
[[parts.chapters]]
directory="late"
scenes=["off.txt"]
[[backmatter]]
directory="end"
title="Credits"
scenes=["thanks.txt"]
)";
void put(QString path, QByteArray bytes) {
    QVERIFY(QDir().mkpath(QFileInfo(path).path()));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    QCOMPARE(file.write(bytes), bytes.size());
}
void populate(const QTemporaryDir &d) {
    put(d.filePath("book.toml"),
        "schema_version=1\n[book]\ntitle='Example'\nauthor='Writer'\nlanguage='en'");
    put(d.filePath("markup.toml"), "[tags]");
    put(d.filePath("structure.toml"), manifest);
    put(d.filePath("dedication.txt"), "For you");
    put(d.filePath(chapter + "z.txt"), "One [emphasis]🙂[/emphasis]\r\nTwo");
    put(d.filePath(chapter + "é.txt"), "Hidden");
    put(d.filePath(chapter + "b.txt"), "Third");
    put(d.filePath(chapter + "extra.txt"), "Extra");
    put(d.filePath("manuscript/z/named/intro.txt"), "Intro");
    put(d.filePath("manuscript/a/late/off.txt"), "Disabled");
    put(d.filePath("backmatter/end/thanks.txt"), "Thanks");
    put(d.filePath("assets/deep/z"), "text");
    put(d.filePath("assets/deep/a"), "text");
    put(d.filePath("other-files/refs/test.md"), "<b>plain</b>");
    put(d.filePath("export-profiles/print.toml"), "target='pdf'");
    for (auto dir : {"build", ".git", ".rustaaja-gui"})
        put(d.filePath(QString(dir) + "/hidden"), "hidden");
}
QModelIndex findPath(QTreeView *tree, QString path) {
    auto model = tree->model();
    return model
        ->match(model->index(0, 0), Browser::Path, path, 1, Qt::MatchExactly | Qt::MatchRecursive)
        .value(0);
}
void click(QTreeView *tree, const QString &path, Qt::KeyboardModifiers mods = Qt::NoModifier) {
    auto index = findPath(tree, path);
    QVERIFY(index.isValid());
    tree->scrollTo(index);
    auto point = tree->visualRect(index).center();
    point.setX(qMin(point.x(), tree->viewport()->width() - 8));
    QCOMPARE(tree->indexAt(point), index);
    QTest::mouseClick(tree->viewport(), Qt::LeftButton, mods, point);
}
} // namespace
class BrowserTest : public QObject {
    Q_OBJECT
  private slots:
    void examples() {
        CliClient cli(REAL_CLI);
        for (auto path : {EXAMPLES "/example-novel", EXAMPLES "/wanderers-journal-2"}) {
            auto root = QDir(path).canonicalPath();
            QVERIFY(!root.isEmpty());
            ProjectFiles files(root);
            Catalog book(files);
            QVERIFY2(book.errors.isEmpty(), qPrintable(book.errors.values().join(" ")));
            QSignalSpy spy(&cli, &CliClient::finished);
            QVERIFY(cli.start({root, {"tree"}}));
            QVERIFY(spy.wait(10000));
            auto result = spy.first().first().value<Result>();
            QCOMPARE(result.outcome, Outcome::Success);
            QStringList local, reported;
            std::function<void(QString)> visit = [&](QString parent) {
                for (auto child : book.disk.children.value(parent)) {
                    if (!book.registered.contains(child))
                        continue;
                    local << child;
                    visit(child);
                }
            };
            visit("manuscript");
            visit("backmatter");
            for (auto event : result.events) {
                if (event["event"] != "tree_node")
                    continue;
                auto name = event["path"].toString();
                reported << name;
                auto item = book.registered.value(name);
                QCOMPARE(item.enabled, event["enabled"].toBool());
                QCOMPARE(item.active, event["effective_enabled"].toBool());
                if (!item.scene)
                    QCOMPARE(item.heading, event["label"].toString());
            }
            QCOMPARE(local, reported);
        }
    }
    void inventory() {
        QTemporaryDir d;
        populate(d);
        ProjectFiles files(d.path());
        Catalog c(files);
        QVERIFY2(c.errors.isEmpty(), qPrintable(c.errors.values().join(" ")));
        QCOMPARE(c.title, "Example");
        QCOMPARE(c.disk.children["manuscript"], QStringList({"manuscript/z", "manuscript/a"}));
        QCOMPARE(c.disk.children["manuscript/z/ch"],
                 QStringList({chapter + "z.txt", chapter + "é.txt", chapter + "b.txt",
                              chapter + "extra.txt"}));
        QCOMPARE(c.disk.children["assets/deep"], QStringList({"assets/deep/a", "assets/deep/z"}));
        QCOMPARE(c.registered["manuscript/z/ch"].heading, "Chapter 1 — A Beginning");
        QCOMPARE(c.registered["manuscript/z/named"].heading, "Bridge");
        QCOMPARE(c.registered["backmatter/end"].heading, "Credits");
        QCOMPARE(c.firstScene, chapter + "z.txt");
        QVERIFY(!c.registered[chapter + "é.txt"].enabled);
        auto off = c.registered["manuscript/a/late/off.txt"];
        QVERIFY(off.enabled && !off.active);
        QVERIFY(!c.registered.contains(chapter + "extra.txt"));
        QVERIFY(c.disk.entries.contains("dedication.txt"));
        QVERIFY(!c.disk.entries.contains("build"));
        QVERIFY(!c.disk.entries.contains(".git"));
        QVERIFY(!c.disk.entries.contains(".rustaaja-gui"));
        QCOMPARE(Catalog(files).disk.entries.size(), c.disk.entries.size());
    }
    void projectRoot() {
        QTemporaryDir d;
        populate(d);
        put(d.filePath("outline.md"), "My outline");
        put(d.filePath("notes/world.txt"), "World");
        put(d.filePath("notes/build/index.txt"), "Nested");
        Preview preview;
        Browser browser(d.path(), &preview);
        auto tree = browser.view();
        auto other = findPath(tree, ProjectFiles::otherRoot);
        QVERIFY(other.isValid());
        QVERIFY(!(other.flags() & Qt::ItemIsEditable));
        for (auto path : {"outline.md", "notes", "other-files"})
            QCOMPARE(findPath(tree, path).parent(), other);
        for (auto path : {"assets", "book.toml", "structure.toml", "manuscript", "dedication.txt"})
            QVERIFY(!findPath(tree, path).parent().isValid());
        for (auto path : {"build", ".git", ".rustaaja-gui"})
            QVERIFY(!findPath(tree, path).isValid());
        QVERIFY(findPath(tree, "notes/build/index.txt").isValid());
        auto inputs = browser.projectFiles().scan(ProjectFiles::Scope::CompilerInputs);
        QVERIFY(!inputs.entries.contains("notes/world.txt"));
        QVERIFY(!inputs.entries.contains("outline.md"));
        QVERIFY(inputs.entries.contains("structure.toml"));
        QVERIFY(inputs.entries.contains(chapter + "z.txt"));
        QVERIFY(browser.reveal("outline.md"));
        QCOMPARE(preview.source->toPlainText(), "My outline");
        QVERIFY(!preview.source->isReadOnly());
        QVERIFY(!preview.source->isProse());
        QVERIFY(browser.reveal("notes/world.txt"));
        QCOMPARE(preview.source->toPlainText(), "World");
        QVERIFY(!preview.source->isReadOnly());
    }
    void confinement() {
        QTemporaryDir d, outside;
        populate(d);
        auto secret = outside.filePath("secret");
        put(secret, "private");
        QVERIFY(QFile::link(outside.path(), d.filePath("other-files/link")));
        QVERIFY(QFile::link(secret, d.filePath("other-files/soft")));
        QCOMPARE(
            ::link(QFile::encodeName(secret), QFile::encodeName(d.filePath("other-files/hard"))),
            0);
        QCOMPARE(::mkfifo(QFile::encodeName(d.filePath("other-files/pipe")), 0600), 0);
        auto invalid = QFile::encodeName(d.filePath("other-files/")) + char(0xff);
        int fd = ::open(invalid, O_CREAT | O_WRONLY, 0600);
        QVERIFY(fd >= 0);
        ::close(fd);
        ProjectFiles files(d.path());
        auto scan = files.scan();
        QVERIFY(::unlink(invalid) == 0);
        QVERIFY(!scan.warnings.isEmpty());
        QVERIFY(!scan.entries.contains("other-files/link/secret"));
        for (auto path :
             {"other-files/soft", "other-files/hard", "other-files/link", "other-files/pipe"})
            QCOMPARE(scan.entries[path].type, Entry::Blocked);
        for (auto path : {"other-files/link/secret", "other-files/soft", "other-files/hard",
                          "other-files/pipe", "../secret", "/book.toml",
                          "other-files//refs/test.md", "./book.toml", "other-files\\refs"})
            QVERIFY2(!files.read(path, 1024).error.isEmpty(), path);
        QVERIFY(!files.read("book.toml", 2).error.isEmpty());
        QVERIFY(QDir(d.path()).rename("other-files/refs", "other-files/before"));
        QVERIFY(QFile::link(outside.path(), d.filePath("other-files/refs")));
        QVERIFY(!files.read("other-files/refs/secret", 1024).error.isEmpty());
        for (auto name : {"../secret", "a/b", "/root", ".."}) {
            auto bad = manifest;
            bad.replace("z.txt", name);
            put(d.filePath("structure.toml"), bad);
            Catalog c(files);
            QVERIFY(!c.hasStructure && c.registered.isEmpty());
        }
    }
    void spellingFiles() {
        QTemporaryDir d;
        populate(d);
        const auto first = chapter + "z.txt", second = chapter + "é.txt";
        const QString last = "backmatter/end/thanks.txt";
        put(d.filePath("markup.toml"), "[tags.voice]\nkind='inline'");
        put(d.filePath(first), "zzqxx word qxxzz");
        put(d.filePath(second), "zzqqyy word zzqxz");
        put(d.filePath(chapter + "b.txt"), "zzttxx zzttzz");
        put(d.filePath(chapter + "extra.txt"), "zzxyz");
        put(d.filePath("manuscript/z/named/intro.txt"), "[voice]zzqqxx");
        put(d.filePath(last), "😀 [voice]zzq[/voice]yzy word zzyyzz");
        Preview preview;
        Browser browser(d.path(), &preview);
        browser.spelling.ignore("zzttxx");
        QVERIFY(browser.spelling.learn("zzttzz").isEmpty());
        preview.resize(850, 360);
        preview.show();
        auto e = preview.source;
        auto prev = preview.findChild<QToolButton *>("previousSpelling");
        auto next = preview.findChild<QToolButton *>("nextSpelling");
        QVERIFY(prev && prev->isVisible() && next && next->isVisible());
        QCOMPARE(e->filename(), first);
        e->moveCursor(QTextCursor::End);
        QVERIFY(e->replace(" zzxyzz"));
        auto jump = [&](QToolButton *button, const QString &path, const QString &word) {
            QTest::mouseClick(button, Qt::LeftButton, Qt::ControlModifier);
            QTRY_COMPARE(e->filename(), path);
            QCOMPARE(browser.selection(), QStringList{path});
            QCOMPARE(e->textCursor().selectedText(), word);
        };
        jump(next, second, "zzqqyy");
        jump(prev, first, "zzxyzz");
        QVERIFY(browser.documents.find(first)->dirty());
        jump(next, second, "zzqqyy");
        jump(next, last, "zzqyzy");
        QVERIFY(!browser.documents.find(chapter + "b.txt"));
        jump(next, first, "zzqxx");
        jump(prev, last, "zzyyzz");
        jump(prev, second, "zzqxz");
        // A later click or edit supersedes the pending cross-file jump.
        QTest::mouseClick(next, Qt::LeftButton, Qt::ControlModifier);
        QTest::mouseClick(next, Qt::LeftButton);
        QTRY_COMPARE(e->textCursor().selectedText(), "zzqqyy");
        QTRY_VERIFY(!browser.findChild<QFutureWatcherBase *>("spellingScan"));
        QCOMPARE(e->filename(), second);
        QTest::mouseClick(prev, Qt::LeftButton, Qt::ControlModifier);
        QVERIFY(e->replace("word"));
        QTRY_VERIFY(!browser.findChild<QFutureWatcherBase *>("spellingScan"));
        QCOMPARE(e->filename(), second);
    }
    void spellingFullCircle() {
        QTemporaryDir d;
        populate(d);
        const auto first = chapter + "z.txt";
        put(d.filePath(first), "zzqxx\n" + QByteArray("word\n").repeated(100) + "zzqqyy");
        Preview preview;
        Browser browser(d.path(), &preview);
        preview.resize(850, 360);
        preview.show();
        auto e = preview.source;
        e->goTo(60);
        e->moveCursor(QTextCursor::NextWord, QTextCursor::KeepAnchor);
        auto cursor = e->textCursor();
        auto scroll = e->verticalScrollBar()->value();
        QSignalSpy opened(e, &RawEdit::modeChanged);
        for (auto name : {"nextSpelling", "previousSpelling"}) {
            auto button = preview.findChild<QToolButton *>(name);
            QVERIFY(button);
            QTest::mouseClick(button, Qt::LeftButton, Qt::ControlModifier);
            QVERIFY(browser.findChild<QFutureWatcherBase *>("spellingScan"));
            QTRY_VERIFY(!browser.findChild<QFutureWatcherBase *>("spellingScan"));
            QCOMPARE(opened.count(), 0);
            QCOMPARE(e->filename(), first);
            QCOMPARE(e->textCursor().position(), cursor.position());
            QCOMPARE(e->textCursor().anchor(), cursor.anchor());
            QCOMPARE(e->verticalScrollBar()->value(), scroll);
        }
    }
    void browsing() {
        QTemporaryDir d;
        populate(d);
        {
            Window w(d.filePath("absent"));
            QVERIFY(w.openProject(d.path()));
            w.show();
            QVERIFY(QTest::qWaitForWindowExposed(&w));
            auto tree = w.findChild<QTreeView *>();
            auto text = w.findChild<QTextEdit *>();
            QVERIFY(tree && text && text->isVisible() && !text->isReadOnly());
            QCOMPARE(w.findChildren<QTextEdit *>().size(), 1);
            QVERIFY(!w.findChild<QTabWidget *>());
            QCOMPARE(text->toPlainText(), "One [emphasis]🙂[/emphasis]\nTwo");
            QCOMPARE(findPath(tree, chapter + "é.txt").data(Browser::Status).toString(),
                     "Disabled");
            QCOMPARE(findPath(tree, "manuscript/a/late/off.txt").data(Browser::Status).toString(),
                     "Inherited disabled");
            QCOMPARE(findPath(tree, chapter + "extra.txt").data(Browser::Status).toString(),
                     "Unregistered");
            tree->expandAll();
            auto other = findPath(tree, ProjectFiles::otherRoot);
            QCOMPARE(other.data().toString(), "Other files");
            QCOMPARE(findPath(tree, "other-files").parent(), other);
            QCOMPARE(findPath(tree, "other-files").data().toString(), "other-files");
            click(tree, "other-files/refs/test.md");
            QCOMPARE(text->toPlainText(), "<b>plain</b>");
            click(tree, chapter + "é.txt");
            QCOMPARE(text->toPlainText(), "Hidden");
            click(tree, chapter + "z.txt", Qt::ControlModifier);
            QCOMPARE(tree->selectionModel()->selectedRows().size(), 2);
            QCOMPARE(text->toPlainText(), "Hidden");
            click(tree, chapter + "z.txt");
            click(tree, chapter + "b.txt", Qt::ShiftModifier);
            QCOMPARE(tree->selectionModel()->selectedRows().size(), 3);
            QCOMPARE(text->toPlainText(), "One [emphasis]🙂[/emphasis]\nTwo");
            tree->collapse(findPath(tree, "assets"));
            w.close();
        }
        Window restored(d.filePath("absent"));
        QVERIFY(restored.openProject(d.path()));
        auto tree = restored.findChild<QTreeView *>();
        QCOMPARE(tree->selectionModel()->selectedRows().size(), 3);
        QVERIFY(!tree->isExpanded(findPath(tree, "assets")));
        QVERIFY(tree->isExpanded(findPath(tree, "other-files")));
        QCOMPARE(restored.findChild<QLabel *>("filePath")->text(), chapter + "z.txt");
        ProjectFiles files(d.path());
        QCOMPARE(files.read("structure.toml", 8192).bytes, manifest);
        QCOMPARE(files.read(chapter + "z.txt", 1024).bytes, "One [emphasis]🙂[/emphasis]\r\nTwo");
    }
    void refresh() {
        QTemporaryDir d;
        populate(d);
        Preview viewer;
        Browser browser(d.path(), &viewer);
        auto tree = browser.findChild<QTreeView *>();
        auto text = viewer.findChild<QTextEdit *>();
        auto index = findPath(tree, chapter + "z.txt");
        QVERIFY(index.isValid());
        QCOMPARE(findPath(tree, "manuscript/z").data().toString(), "z");
        auto folder = findPath(tree, "manuscript/z/ch");
        QCOMPARE(folder.data().toString(), "ch");
        QVERIFY(folder.data(Qt::ToolTipRole).toString().contains("Chapter 1 — A Beginning"));
        tree->setCurrentIndex(index);
        tree->expand(findPath(tree, "other-files"));
        put(d.filePath(chapter + "z.txt"), "Changed");
        put(d.filePath("structure.toml"), "parts = [");
        put(d.filePath("other-files/new.txt"), "New text");
        browser.reload();
        QCOMPARE(text->toPlainText(), "Changed");
        QVERIFY(tree->isExpanded(findPath(tree, "other-files")));
        QCOMPARE(tree->selectionModel()->selectedRows().first().data(Browser::Path).toString(),
                 chapter + "z.txt");
        QCOMPARE(findPath(tree, "manuscript/z/ch").data(Browser::Heading).toString(),
                 "Chapter 1 — A Beginning");
        QCOMPARE(findPath(tree, chapter + "z.txt").data(Browser::Status).toString(), "Unverified");
        QCOMPARE(findPath(tree, chapter + "z.txt").row(), 0);
        QVERIFY(findPath(tree, "other-files/new.txt").isValid());
        put(d.filePath("structure.toml"), manifest);
        QVERIFY(QFile::remove(d.filePath(chapter + "z.txt")));
        browser.reload();
        QCOMPARE(findPath(tree, chapter + "z.txt").data(Browser::Status).toString(), "Missing");
        QVERIFY(text->toPlainText().isEmpty());
    }
    void repairs() {
        QTemporaryDir d;
        populate(d);
        put(d.filePath("structure.toml"), "[[broken");
        put(d.filePath("export-profiles/print.toml"), "bad = [");
        put(d.filePath("book.toml"), "schema_version=99");
        ProjectFiles files(d.path());
        Catalog c(files);
        QCOMPARE(c.errors.size(), 3);
        QVERIFY(!c.hasStructure);
        Window w(REAL_CLI);
        QVERIFY(w.openProject(d.path()));
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        auto tree = w.findChild<QTreeView *>();
        auto text = w.findChild<QTextEdit *>();
        tree->expandAll();
        QCOMPARE(findPath(tree, chapter + "z.txt").data(Browser::Status).toString(), "Unverified");
        click(tree, "structure.toml");
        QCOMPARE(text->toPlainText(), "[[broken");
        click(tree, "export-profiles/print.toml");
        QCOMPARE(text->toPlainText(), "bad = [");
        click(tree, chapter + "extra.txt");
        QCOMPARE(text->toPlainText(), "Extra");
        auto cli = w.findChild<CliClient *>();
        QTRY_VERIFY(!cli->busy());
        QVERIFY(text->isReadOnly());
        QCOMPARE(text->toPlainText(), "Extra");
    }
    void previews() {
        QTemporaryDir d;
        ProjectFiles files(d.path());
        Preview viewer;
        viewer.resize(640, 420);
        viewer.show();
        auto stack = viewer.findChild<QStackedWidget *>();
        auto show = [&](QString path) {
            viewer.showFile(files, path, files.scan().entries.value(path));
        };
        for (auto ext : {"png", "jpg"}) {
            QImage image(1000, 250, QImage::Format_RGB32);
            image.fill(Qt::green);
            auto path = QString("assets/plate.") + ext;
            QVERIFY(QDir().mkpath(d.filePath("assets")));
            QVERIFY(image.save(d.filePath(path)));
            auto bytes = files.read(path, 1024 * 1024).bytes;
            show(path);
            QCOMPARE(stack->currentIndex(), 2);
            QVERIFY(!viewer.grab().isNull());
            QCOMPARE(files.read(path, 1024 * 1024).bytes, bytes);
        }
        put(d.filePath("assets/bad.png"), "\x89PNG\r\n\x1a\n");
        QFile huge(d.filePath("assets/large.jpg"));
        QVERIFY(huge.open(QIODevice::WriteOnly));
        QVERIFY(huge.resize(65 * 1024 * 1024));
        huge.close();
        put(d.filePath("assets/font.ttf"), QByteArray(2048, 0));
        put(d.filePath("assets/file.svg"), "<svg/>");
        put(d.filePath("other-files/data.bin"), QByteArray(10, 0));
        put(d.filePath("other-files/bad.txt"), QByteArray(1, char(0xff)));
        for (auto path : {"assets/large.jpg", "assets/bad.png", "assets/font.ttf",
                          "assets/file.svg", "other-files/data.bin", "other-files/bad.txt"}) {
            show(path);
            QCOMPARE(stack->currentIndex(), 0);
            QCOMPARE(viewer.findChild<QLabel *>("filePath")->text(), path);
            QVERIFY(viewer.findChild<QTextEdit *>()->toPlainText().isEmpty());
            if (QString(path).endsWith("ttf"))
                QVERIFY(viewer.findChild<QLabel *>("muted")->text().contains("KiB"));
        }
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
    BrowserTest suite;
    return QTest::qExec(&suite, argc, argv);
}
#include "browser.moc"
