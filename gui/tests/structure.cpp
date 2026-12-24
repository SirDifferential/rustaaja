#include "project/structure.h"
#include "app/browser.h"
#include "app/window.h"
#include <QComboBox>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QtTest>
#include <unistd.h>
using namespace rustaaja;
namespace {
const QString p = "manuscript/p", ch = p + "/ch", next = "manuscript/q/end", one = ch + "/1.txt",
              two = ch + "/2.txt";
const QByteArray manifest = R"(# keep me
[[parts]]
directory = "p"
title = "Prólogo" # part comment

[[parts.chapters]]
directory = "ch"
title = "Arrival"
scenes = [
  "1.txt", # opening
  { file="2.txt", separator_after="rule", enabled=false },
  "3.txt",
]

[[parts]]
directory='q'
title='Other'

[[parts.chapters]]
directory='end'
scenes=['4.txt']
)";
void put(QString path, QByteArray bytes) {
    QVERIFY(QDir().mkpath(QFileInfo(path).path()));
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    QCOMPARE(f.write(bytes), bytes.size());
}
void project(const QTemporaryDir &d) {
    put(d.filePath("book.toml"),
        "schema_version=1\n[book]\ntitle='Test'\nauthor='Writer'\nlanguage='en'");
    put(d.filePath("structure.toml"), manifest);
    put(d.filePath("markup.toml"), "[tags]");
    for (auto path : {one, two, ch + "/3.txt", next + "/4.txt"})
        put(d.filePath(path), "Some words.");
}
QByteArray read(QString path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray{};
}
MutationResult run(const ProjectFiles &files, Mutation request) {
    auto r = Structure(files).apply(request);
    if (!r.committed || !r.error.isEmpty())
        QTest::qFail(qPrintable(r.error), __FILE__, __LINE__);
    return r;
}
} // namespace
class StructureTest : public QObject {
    Q_OBJECT
  private slots:
    void publicNovel() {
        QTemporaryDir d;
        ProjectFiles example(QDir(EXAMPLES "/wanderers-journal-2").canonicalPath());
        auto inventory = example.scan();
        QVERIFY(inventory.warnings.isEmpty());
        for (auto i = inventory.entries.cbegin(); i != inventory.entries.cend(); ++i) {
            if (i->type == Entry::Directory)
                QVERIFY(QDir().mkpath(d.filePath(i.key())));
            else if (i->type == Entry::File)
                QVERIFY(QFile::copy(example.path() + "/" + i.key(), d.filePath(i.key())));
        }
        ProjectFiles f(d.path());
        auto path = Catalog(f).firstScene;
        QVERIFY(!path.isEmpty());
        auto source = read(d.filePath(path));
        Mutation m(Action::Rename, {path});
        m.name = "revised.txt";
        auto dest = run(f, m).selected.first();
        QCOMPARE(read(d.filePath(dest)), source);
        QProcess cli;
        cli.setWorkingDirectory(d.path());
        cli.start(REAL_CLI, {"tree"});
        QVERIFY(cli.waitForFinished());
        QCOMPARE(cli.exitCode(), 0);
        m.paths = {dest};
        m.name = path.section('/', -1);
        run(f, m);
        QCOMPARE(read(d.filePath(path)), source);
        QCOMPARE(Catalog(f).firstScene, path);
        QCOMPARE(example.scan().entries, inventory.entries);
    }
    void interruptedCleanup() {
        QTemporaryDir d;
        project(d);
        ProjectFiles f(d.path(), [&](auto) {
            auto staging =
                QDir(d.filePath(p)).entryList({".rustaaja-delete-*"}, QDir::Dirs | QDir::Hidden);
            if (!staging.isEmpty())
                put(d.filePath(p + "/" + staging.first() + "/new"), "unconfirmed");
            return QString();
        });
        Mutation m(Action::Remove, {ch});
        m.confirmed = true;
        auto r = Structure(f).apply(m);
        QVERIFY(r.committed && r.unsafe);
        auto staging =
            QDir(d.filePath(p)).entryList({".rustaaja-delete-*"}, QDir::Dirs | QDir::Hidden);
        QCOMPARE(staging.size(), 1);
        QVERIFY(r.error.contains(staging.first()));
        QCOMPARE(read(d.filePath(p + "/" + staging.first() + "/new")), "unconfirmed");
    }
    void treeMenu() {
        QTemporaryDir d;
        project(d);
        Window w(d.filePath("missing"));
        QVERIFY(w.openProject(d.path()));
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        auto tree = w.findChild<QTreeView *>("projectTree");
        QVERIFY(tree);
        auto menu = tree->findChild<QMenu *>("treeMenu");
        QVERIFY(menu);
        QStringList actions;
        for (auto action : menu->actions())
            actions << (action->isSeparator() ? "-" : action->text());
        QCOMPARE(actions, QStringList({"New scene…", "New chapter…", "New part…",
                                       "New back matter chapter…", "-", "Rename…", "Delete…",
                                       "Properties…", "-", "Open in file browser"}));
        auto chapter = tree->currentIndex().parent();
        tree->customContextMenuRequested(tree->visualRect(chapter).center());
        QVERIFY(menu->isVisible());
        QCOMPARE(tree->currentIndex(), chapter);
        QVERIFY(menu->actions().at(7)->isEnabled());
        menu->close();
        auto otherRoot = tree->model()->match(tree->model()->index(0, 0), Browser::Path,
                                              ProjectFiles::otherRoot, 1, Qt::MatchExactly);
        QCOMPARE(otherRoot.size(), 1);
        QCOMPARE(otherRoot.first().data().toString(), "Other files");
        QCOMPARE(otherRoot.first().data(Browser::Kind).toInt(), int(Entry::Directory));
        QVERIFY(!QFileInfo::exists(d.filePath("other-files")));
    }
    void sceneProperties() {
        QTemporaryDir d;
        project(d);
        Window w(d.filePath("missing"));
        QVERIFY(w.openProject(d.path()));
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        auto tree = w.findChild<QTreeView *>("projectTree");
        QVERIFY(tree);
        auto menu = tree->findChild<QMenu *>("treeMenu");
        QVERIFY(menu);
        auto properties = menu->actions().at(7);
        auto change = [&](int row, QString expected, QString nextValue, bool accept) {
            auto chapter = tree->currentIndex().parent();
            auto index = tree->model()->index(row, 0, chapter);
            tree->customContextMenuRequested(tree->visualRect(index).center());
            QVERIFY(properties->isEnabled());
            menu->close();
            QString current;
            QTimer::singleShot(0, &w, [&] {
                auto dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
                if (!dialog)
                    return;
                auto field = dialog->findChild<QComboBox *>();
                if (!field || dialog->findChild<QLineEdit *>()) {
                    dialog->reject();
                    return;
                }
                current = field->currentText();
                field->setCurrentText(nextValue);
                if (accept)
                    dialog->accept();
                else
                    dialog->reject();
            });
            properties->trigger();
            QCOMPARE(current, expected);
        };
        change(0, "default", "none", false);
        QCOMPARE(read(d.filePath("structure.toml")), manifest);
        change(0, "default", "default", true);
        QCOMPARE(read(d.filePath("structure.toml")), manifest);
        change(0, "default", "none", true);
        change(0, "none", "image", false);
        change(1, "rule", "space", true);
        ProjectFiles files(d.path());
        Catalog book(files);
        QCOMPARE(book.registered[one].separator, "none");
        QCOMPARE(book.registered[two].separator, "space");
        QVERIFY(!book.registered[two].enabled);
        QCOMPARE(read(d.filePath(one)), "Some words.");
    }
    void moveToOtherFilesWithoutPrompt() {
        QTemporaryDir d;
        project(d);
        QVERIFY(QDir().mkpath(d.filePath("other-files/drafts")));
        Window w(d.filePath("missing"));
        QVERIFY(w.openProject(d.path()));
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        auto tree = w.findChild<QTreeView *>("projectTree");
        QVERIFY(tree);
        auto browser = dynamic_cast<Browser *>(tree->parentWidget());
        QVERIFY(browser);
        QStringList prompts;
        QTimer dismiss;
        connect(&dismiss, &QTimer::timeout, &w, [&] {
            if (auto dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget())) {
                prompts << dialog->windowTitle();
                dialog->reject();
            }
        });
        dismiss.start(10);
        QVERIFY(browser->reveal(one));
        Mutation toRoot(Action::Move, {one});
        toRoot.parent = ProjectFiles::otherRoot;
        browser->onMutation(toRoot);
        QCOMPARE(read(d.filePath("1.txt")), "Some words.");
        Mutation move(Action::Move, {two});
        move.parent = "other-files/drafts";
        browser->onMutation(move);
        dismiss.stop();
        QVERIFY(prompts.isEmpty());
        QCOMPARE(read(d.filePath("other-files/drafts/2.txt")), "Some words.");
        Catalog book(browser->projectFiles());
        for (auto path : {one, two}) {
            QVERIFY(!QFileInfo::exists(d.filePath(path)));
            QVERIFY(!book.registered.contains(path));
        }
    }
    void roundTripAtChapterEdges() {
        QTemporaryDir d;
        put(d.filePath("notes/first.txt"), "Unmanaged");
        project(d);
        ProjectFiles files(d.path());
        Mutation chapter(Action::Chapter);
        chapter.parent = p;
        chapter.name = "new";
        chapter.numbered = true;
        auto folder = run(files, chapter).selected.first();
        Mutation scene(Action::Scene);
        scene.parent = folder;
        scene.name = "first.txt";
        auto first = run(files, scene).selected.first();
        scene.name = "second.txt";
        auto second = run(files, scene).selected.first();
        put(d.filePath(first), "First scene");
        put(d.filePath(second), "Second scene");
        Preview preview;
        Browser browser(d.path(), &preview);
        browser.show();
        auto tree = browser.view();
        for (auto path : {first, second}) {
            Mutation out(Action::Move, {path});
            out.parent = ProjectFiles::otherRoot;
            auto moved = run(files, out);
            browser.refreshStructure(moved, false);
            auto note = moved.selected.first();
            QCOMPARE(note, path.section('/', -1));
            QCOMPARE(read(d.filePath("notes/first.txt")), "Unmanaged");
            auto remaining = path == first ? second : first;
            QVERIFY(browser.reveal(remaining));
            auto row = tree->currentIndex();
            auto edge = path == first ? row.parent() : tree->indexBelow(row);
            QVERIFY(edge.isValid());
            auto back = browser.dropBetween({note}, edge, path == first);
            QCOMPARE(back.parent, folder);
            QCOMPARE(back.before, path == first ? second : QString());
            auto adjacent = browser.dropBetween({note}, row, path == second);
            QCOMPARE(adjacent.parent, back.parent);
            QCOMPARE(adjacent.before, back.before);
            back.confirmed = true;
            browser.refreshStructure(run(files, back), false);
            QCOMPARE(Catalog(files).disk.children[folder], QStringList({first, second}));
            QVERIFY(!QFileInfo::exists(d.filePath(note)));
        }
        QCOMPARE(read(d.filePath(first)), "First scene");
        QCOMPARE(read(d.filePath(second)), "Second scene");
    }
    void registerOnDrop() {
        QTemporaryDir d;
        project(d);
        put(d.filePath("other-files/draft.txt"), "Draft");
        Window w(d.filePath("missing"));
        QVERIFY(w.openProject(d.path()));
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        auto tree = w.findChild<QTreeView *>("projectTree");
        QVERIFY(tree);
        auto browser = dynamic_cast<Browser *>(tree->parentWidget());
        QVERIFY(browser);
        Mutation move(Action::Move, {"other-files/draft.txt"});
        move.parent = ch;
        QTimer dismiss;
        connect(&dismiss, &QTimer::timeout, &w, [] {
            if (auto dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget()))
                dialog->reject();
        });
        dismiss.start(10);
        browser->onMutation(move);
        dismiss.stop();
        QVERIFY(!QFileInfo::exists(d.filePath("other-files/draft.txt")));
        Catalog book(browser->projectFiles());
        QVERIFY(book.registered.contains(ch + "/draft.txt"));
        QCOMPARE(book.registered[ch + "/draft.txt"].separator, "default");
        QCOMPARE(read(d.filePath(ch + "/draft.txt")), "Draft");
    }
    void window() {
        QSettings().clear();
        QTemporaryDir d;
        project(d);
        Window w(d.filePath("missing"));
        QVERIFY(w.openProject(d.path()));
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        auto tree = w.findChild<QTreeView *>("projectTree");
        auto e = w.findChild<RawEdit *>();
        QVERIFY(tree && e);
        QCOMPARE(e->filename(), one);
        e->moveCursor(QTextCursor::End);
        QTest::keyClicks(e, " added");
        tree->setCurrentIndex(tree->currentIndex().parent());
        QCOMPARE(tree->currentIndex().data(Browser::Path).toString(), ch);
        auto trigger = [&](QString label) {
            for (auto a : w.findChildren<QAction *>())
                if (a->text() == label) {
                    a->trigger();
                    return;
                }
            QFAIL("Action missing");
        };
        auto answer = [&](QString name) {
            QTimer::singleShot(20, &w, [name] {
                auto dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
                QVERIFY(dialog);
                auto field = dialog->findChild<QLineEdit *>("diskName");
                if (!field)
                    dialog->reject();
                QVERIFY(field);
                QVERIFY(!dialog->findChild<QComboBox *>());
                field->setText(name);
                dialog->accept();
            });
        };
        answer("renamed");
        trigger("Rename…");
        auto scene = p + "/renamed/1.txt";
        QCOMPARE(e->filename(), scene);
        QCOMPARE(read(d.filePath(scene)), "Some words. added");
        QCOMPARE(e->textCursor().position(), 17);
        e->history(false);
        QCOMPARE(e->toPlainText(), "Some words.");
        QVERIFY(!QFileInfo::exists(d.filePath(one)));
        answer("empty");
        trigger("New chapter…");
        QCOMPARE(read(d.filePath(scene)), "Some words.");
        QCOMPARE(tree->currentIndex().data(Browser::Path).toString(), p + "/empty");
        QTest::qWait(250);
        answer("start.txt");
        trigger("New scene…");
        auto newFile = p + "/empty/start.txt";
        QCOMPARE(e->filename(), newFile);
        QCOMPARE(tree->currentIndex().data().toString(), "start.txt");
        QCOMPARE(Catalog(ProjectFiles(d.path())).registered[newFile].separator, "default");
        for (bool accept : {false, true}) {
            QTimer::singleShot(20, &w, [=] {
                auto box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
                QVERIFY(box);
                QVERIFY(box->text().contains(newFile));
                if (!accept)
                    box->reject();
                else
                    for (auto button : box->buttons())
                        if (button->text() == "Delete permanently")
                            button->click();
            });
            trigger("Delete…");
            QCOMPARE(QFileInfo::exists(d.filePath(newFile)), !accept);
        }
        QVERIFY(w.close());
    }
    void rollbackCollision() {
        QTemporaryDir d;
        project(d);
        ProjectFiles f(d.path(), [&](auto) {
            put(d.filePath(one), "external");
            return "manifest unavailable";
        });
        Mutation m(Action::Rename, {one});
        m.name = "new.txt";
        auto r = Structure(f).apply(m);
        QVERIFY(r.unsafe && !r.committed);
        QCOMPARE(read(d.filePath(one)), "external");
        QCOMPARE(read(d.filePath(ch + "/new.txt")), "Some words.");
        QCOMPARE(read(d.filePath("structure.toml")), manifest);
    }
    void alternate() {
        QTemporaryDir d;
        project(d);
        ProjectFiles f(d.path());
        put(d.filePath("structure.toml"),
            "parts=[{directory='p',title='A # B',chapters=[]}] # retain\r\n");
        Mutation m(Action::Properties, {p});
        m.title = "Å # 北";
        run(f, m);
        QVERIFY(read(d.filePath("structure.toml")).contains("# retain\r\n"));
        QCOMPARE(Catalog(f).registered[p].title, m.title);
    }
    void compiler() {
        QTemporaryDir d;
        auto root = d.filePath("demo");
        auto cli = [&](QString action) {
            QProcess proc;
            proc.setWorkingDirectory(action == "init" ? d.path() : root);
            proc.start(REAL_CLI,
                       action == "init" ? QStringList{action, root} : QStringList{action});
            return proc.waitForFinished() && proc.exitCode() == 0;
        };
        QVERIFY(cli("init"));
        ProjectFiles files(root);
        auto part = Catalog(files).firstScene.section('/', 0, 1);
        QVERIFY(!part.isEmpty());
        Mutation m(Action::Chapter);
        m.parent = part;
        m.name = "extra";
        m.numbered = true;
        run(files, m);
        QVERIFY(!cli("tree"));
        m = Mutation(Action::Scene);
        m.parent = part + "/extra";
        m.name = "scene.txt";
        run(files, m);
        put(root + "/" + m.parent + "/scene.txt", "A short scene.");
        QVERIFY(cli("tree"));
    }
    void flags() {
        QTemporaryDir d;
        project(d);
        ProjectFiles f(d.path());
        run(f, Mutation(Action::Disable, {p}));
        run(f, Mutation(Action::Disable, {ch}));
        run(f, Mutation(Action::Enable, {p}));
        Catalog c(f);
        QVERIFY(c.registered[one].enabled && !c.registered[one].active);
        run(f, Mutation(Action::Enable, {ch}));
        run(f, Mutation(Action::Disable, {one}));
        run(f, Mutation(Action::Enable, {one}));
        c = Catalog(f);
        QVERIFY(c.registered[one].active);
        QVERIFY(!c.registered[two].active);
        QCOMPARE(c.registered[two].separator, "rule");
        auto data = read(d.filePath("structure.toml"));
        for (auto fragment :
             {"# keep me", "# opening", "# part comment", "title='Other'", "scenes=['4.txt']"})
            QVERIFY2(data.contains(fragment), data.constData());
    }
    void create() {
        QTemporaryDir d;
        project(d);
        ProjectFiles f(d.path());
        Mutation m(Action::Part);
        m.parent = "manuscript";
        m.name = "new";
        m.title = "A new part";
        m.before = p;
        run(f, m);
        auto part = m.parent + "/" + m.name;
        QCOMPARE(Catalog(f).disk.children["manuscript"].first(), part);
        m = Mutation(Action::Chapter);
        m.parent = part;
        m.name = "chap";
        m.numbered = true;
        run(f, m);
        auto chapter = part + "/chap";
        QVERIFY(QDir(d.filePath(chapter)).isEmpty());
        QCOMPARE(Catalog(f).registered[chapter].heading, "Chapter 1");
        m = Mutation(Action::Scene);
        m.parent = chapter;
        m.name = "élan.txt";
        m.separator = "space";
        run(f, m);
        auto scene = chapter + "/" + m.name;
        QCOMPARE(Catalog(f).registered[scene].separator, "space");
        QVERIFY(QFileInfo::exists(d.filePath(scene)));
        QVERIFY(!Structure(f).apply(m).committed);
        m = Mutation(Action::Properties, {scene});
        m.separator = "image";
        run(f, m);
        QCOMPARE(Catalog(f).registered[scene].separator, "image");
        m = Mutation(Action::Properties, {chapter});
        m.title = "A named chapter";
        run(f, m);
        QCOMPARE(Catalog(f).registered[chapter].heading, m.title);
        m = Mutation(Action::Rename, {part});
        m.name = "again";
        run(f, m);
        QVERIFY(Catalog(f).registered.contains("manuscript/again/chap/élan.txt"));
        QCOMPARE(Catalog(f).registered["manuscript/again"].title, "A new part");
    }
    void visualNamesAndCollisions() {
        QTemporaryDir d;
        project(d);
        ProjectFiles files(d.path());
        Mutation label(Action::Rename, {two});
        label.name = "2.txt";
        label.visualName = "Arrival · Ω";
        run(files, label);
        QCOMPARE(read(d.filePath("structure.toml")), manifest);
        QCOMPARE(TreeNames(files).label(two), *label.visualName);
        put(d.filePath(next + "/2.txt"), "Other");
        put(d.filePath(next + "/2-2.txt"), "Also kept");
        Mutation scene(Action::Move, {two});
        scene.parent = next;
        auto moved = next + "/2-3.txt";
        QCOMPARE(run(files, scene).selected, QStringList{moved});
        QCOMPARE(read(d.filePath(moved)), "Some words.");
        QCOMPARE(read(d.filePath(next + "/2.txt")), "Other");
        QCOMPARE(read(d.filePath(next + "/2-2.txt")), "Also kept");
        QCOMPARE(TreeNames(files).label(moved), *label.visualName);
        auto reg = Catalog(files).registered.value(moved);
        QCOMPARE(reg.separator, "rule");
        QVERIFY(!reg.enabled);
        Mutation chapter(Action::Move, {next});
        chapter.parent = p;
        put(d.filePath(p + "/end/keep.txt"), "Kept");
        auto folder = p + "/end-2";
        QCOMPARE(run(files, chapter).selected, QStringList{folder});
        QCOMPARE(read(d.filePath(p + "/end/keep.txt")), "Kept");
        QCOMPARE(TreeNames(files).label(folder), "end");
        QCOMPARE(TreeNames(files).label(folder + "/2-3.txt"), *label.visualName);
        QVERIFY(Catalog(files).registered.contains(folder + "/2-3.txt"));
        Mutation remove(Action::Remove, {folder});
        remove.confirmed = true;
        run(files, remove);
        QVERIFY(TreeNames(files).labels.isEmpty());
    }
    void nameRollback() {
        QTemporaryDir d;
        project(d);
        ProjectFiles files(d.path(), [](QString path) {
            return path == TreeNames::path ? QString("Names unavailable") : QString();
        });
        Mutation rename(Action::Rename, {one});
        rename.name = "other.txt";
        rename.visualName = "First";
        auto result = Structure(files).apply(rename);
        QCOMPARE(result.error, "Names unavailable");
        QVERIFY(!result.unsafe && !result.committed);
        QCOMPARE(read(d.filePath(one)), "Some words.");
        QCOMPARE(read(d.filePath("structure.toml")), manifest);
        QVERIFY(!QFileInfo::exists(d.filePath(ch + "/other.txt")));
        put(d.filePath(TreeNames::path), "broken = [");
        QVERIFY(!Structure(files).apply(rename).committed);
        QCOMPARE(read(d.filePath(TreeNames::path)), "broken = [");
    }
    void renameTree() {
        QTemporaryDir d;
        project(d);
        Window w(d.filePath("missing"));
        QVERIFY(w.openProject(d.path()));
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        auto tree = w.findChild<QTreeView *>("projectTree");
        QVERIFY(tree);
        auto editor = w.findChild<RawEdit *>();
        QVERIFY(editor);
        QCOMPARE(tree->currentIndex().data().toString(), "1.txt");
        QTimer::singleShot(0, &w, [] {
            auto dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            QVERIFY(dialog);
            auto disk = dialog->findChild<QLineEdit *>("diskName");
            auto visual = dialog->findChild<QLineEdit *>("visualName");
            if (!disk || !visual)
                dialog->reject();
            QVERIFY(disk && visual);
            QCOMPARE(visual->text(), "1.txt");
            disk->setText("draft.txt");
            visual->setText("First encounter");
            dialog->accept();
        });
        for (auto action : w.findChildren<QAction *>())
            if (action->text() == "Rename…")
                action->trigger();
        QCOMPARE(tree->currentIndex().data().toString(), "First encounter");
        QCOMPARE(editor->filename(), ch + "/draft.txt");
        auto point = tree->visualRect(tree->currentIndex()).center();
        QTest::mouseDClick(tree->viewport(), Qt::LeftButton, Qt::NoModifier, point);
        QTest::qWait(QApplication::doubleClickInterval() + 50);
        QVERIFY(!tree->findChild<QLineEdit *>());
        QTest::mouseClick(tree->viewport(), Qt::LeftButton, Qt::NoModifier, point);
        QTRY_VERIFY(tree->findChild<QLineEdit *>());
        auto edit = tree->findChild<QLineEdit *>();
        auto original = read(d.filePath("structure.toml"));
        QCOMPARE(edit->text(), "First encounter");
        QVERIFY(edit->height() >= edit->minimumSizeHint().height());
        QVERIFY(tree->visualRect(tree->currentIndex()).contains(edit->geometry()));
        QTest::keyClicks(edit, "Arrival / revised");
        QTest::keyClick(edit, Qt::Key_Return);
        QTRY_COMPARE(tree->currentIndex().data().toString(), "Arrival / revised");
        QCOMPARE(editor->filename(), ch + "/draft.txt");
        QCOMPARE(read(d.filePath(ch + "/draft.txt")), "Some words.");
        QCOMPARE(read(d.filePath("structure.toml")), original);
        QCOMPARE(TreeNames(ProjectFiles(d.path())).label(ch + "/draft.txt"), "Arrival / revised");
    }
    void moves() {
        QTemporaryDir d;
        project(d);
        ProjectFiles f(d.path());
        Mutation m(Action::Move, {ch + "/3.txt", two});
        m.parent = ch;
        m.before = one;
        run(f, m);
        QCOMPARE(Catalog(f).disk.children[ch], QStringList({two, ch + "/3.txt", one}));
        m.parent = next;
        m.before = next + "/4.txt";
        run(f, m);
        auto c = Catalog(f);
        QCOMPARE(c.disk.children[next],
                 QStringList({next + "/2.txt", next + "/3.txt", next + "/4.txt"}));
        QVERIFY(!c.registered[next + "/2.txt"].enabled);
        QCOMPARE(c.registered[next + "/2.txt"].separator, "rule");
        QCOMPARE(read(d.filePath(next + "/2.txt")), "Some words.");
        QVERIFY(!QFileInfo::exists(d.filePath(two)));
        m = Mutation(Action::Move, {ch});
        m.parent = "manuscript/q";
        run(f, m);
        QVERIFY(Catalog(f).registered.contains("manuscript/q/ch/1.txt"));
        m = Mutation(Action::Move, {"manuscript/q/ch"});
        m.parent = "backmatter";
        QVERIFY(!Structure(f).apply(m).committed);
        m.confirmed = true;
        run(f, m);
        QCOMPARE(Catalog(f).registered["backmatter/ch"].title, "Arrival");
    }
    void splitAndReunite_data() {
        QTest::addColumn<bool>("numbered");
        QTest::newRow("named") << false;
        QTest::newRow("untitled") << true;
    }
    void splitAndReunite() {
        QFETCH(bool, numbered);
        QTemporaryDir d;
        project(d);
        auto source = manifest.left(manifest.lastIndexOf("[[parts]]"));
        if (numbered)
            source.replace("title = \"Arrival\"", "numbered = true");
        put(d.filePath("structure.toml"), source);
        Window w(d.filePath("missing"));
        QVERIFY(w.openProject(d.path()));
        auto tree = w.findChild<QTreeView *>("projectTree");
        QVERIFY(tree);
        auto browser = dynamic_cast<Browser *>(tree->parentWidget());
        QVERIFY(browser);
        auto &files = browser->projectFiles();
        QStringList prompts;
        QTimer dismiss;
        connect(&dismiss, &QTimer::timeout, &w, [&] {
            if (auto dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget())) {
                prompts << dialog->windowTitle();
                if (auto title = dialog->findChild<QLineEdit *>("publishedTitle")) {
                    title->setText("Temporary part");
                    dialog->accept();
                } else
                    dialog->reject();
            }
        });
        dismiss.start(10);
        auto move = [&](QString from, QString to) {
            Mutation m(Action::Move, {from});
            m.parent = to;
            browser->onMutation(m);
        };
        move(p, ProjectFiles::otherRoot);
        QVERIFY(Catalog(files).registered.isEmpty());
        move("p/ch", "manuscript");
        QCOMPARE(Catalog(files).registered.size(), 1);
        QCOMPARE(Catalog(files).registered["manuscript/ch"].title,
                 numbered ? "Temporary part" : "Arrival");
        move("p", "manuscript");
        move("manuscript/ch", p);
        QCOMPARE(prompts, numbered ? QStringList{"Register in manuscript"} : QStringList{});
        Catalog book(files);
        QCOMPARE(book.registered.size(), 5);
        QCOMPARE(book.registered[p].title, QString("Prólogo"));
        QCOMPARE(book.registered[ch].title, numbered ? "" : "Arrival");
        QCOMPARE(book.registered[ch].numbered, numbered);
        QVERIFY(!book.registered[two].enabled);
        QCOMPARE(book.registered[two].separator, "rule");
        QCOMPARE(read(d.filePath(one)), "Some words.");
        QVERIFY(browser->reveal(one));
        auto scene = tree->currentIndex();
        QCOMPARE(scene.data(Qt::AccessibleDescriptionRole).toString(), "Scene");
        QCOMPARE(scene.parent().data(Qt::AccessibleDescriptionRole).toString(), "Chapter");
        QCOMPARE(scene.parent().parent().data(Qt::AccessibleDescriptionRole).toString(), "Part");
        QVERIFY(scene.parent().data(Qt::ForegroundRole) !=
                scene.parent().parent().data(Qt::ForegroundRole));
    }
    void recursiveRegistration() {
        QTemporaryDir d;
        project(d);
        ProjectFiles files(d.path());
        Mutation reorder(Action::Move, {two});
        reorder.parent = ch;
        reorder.before = one;
        run(files, reorder);
        Mutation out(Action::Move, {p});
        out.parent = ProjectFiles::otherRoot;
        run(files, out);
        Mutation rename(Action::Rename, {"p"});
        rename.name = "draft";
        run(files, rename);
        QString base = "draft";
        for (auto path : {"/ch/10.txt", "/ch/4.txt", "/ch/picture.png", "/ch/deep/a.txt",
                          "/extra/test.txt", "/loose.txt"})
            put(d.filePath(base + path), "Extra");
        Mutation back(Action::Move, {base});
        back.parent = "manuscript";
        back.confirmed = true;
        run(files, back);
        Catalog book(files);
        QString part = "manuscript/draft", folder = part + "/ch";
        QCOMPARE(book.disk.children[part].first(), folder);
        QCOMPARE(book.disk.children[folder].mid(0, 5),
                 QStringList({folder + "/2.txt", folder + "/1.txt", folder + "/3.txt",
                              folder + "/4.txt", folder + "/10.txt"}));
        QVERIFY(!book.registered[folder + "/2.txt"].enabled);
        QCOMPARE(book.registered[folder + "/2.txt"].separator, "rule");
        QVERIFY(book.registered[part + "/extra"].numbered);
        QVERIFY(book.registered.contains(part + "/extra/test.txt"));
        for (auto path : {"/ch/picture.png", "/ch/deep/a.txt", "/loose.txt"})
            QVERIFY(!book.registered.contains(part + path));
        QProcess cli;
        cli.setWorkingDirectory(d.path());
        cli.start(REAL_CLI, {"tree"});
        QVERIFY(cli.waitForFinished());
        QCOMPARE(cli.exitCode(), 0);
    }
    void blockedConversions() {
        QTemporaryDir d;
        project(d);
        ProjectFiles files(d.path());
        Mutation move(Action::Move, {p});
        move.parent = "manuscript/q";
        QVERIFY(Structure(files).apply(move).error.contains("registered chapters"));
        move.paths = {ch};
        move.parent = "manuscript";
        QVERIFY(Structure(files).apply(move).error.contains("registered scenes"));
        move.paths = {one};
        QVERIFY(Structure(files).apply(move).error.contains("chapter"));
        QCOMPARE(read(d.filePath("structure.toml")), manifest);
        QCOMPARE(read(d.filePath(one)), "Some words.");
    }
    void registrationRollback() {
        QTemporaryDir d;
        project(d);
        ProjectFiles files(d.path(), [](QString path) {
            return path == TreeNames::path ? QString("Cannot write history") : QString();
        });
        Mutation out(Action::Move, {p});
        out.parent = ProjectFiles::otherRoot;
        auto r = Structure(files).apply(out);
        QVERIFY(!r.committed && !r.unsafe);
        QCOMPARE(r.error, "Cannot write history");
        QCOMPARE(read(d.filePath("structure.toml")), manifest);
        QCOMPARE(read(d.filePath(two)), "Some words.");
        QVERIFY(!QFileInfo::exists(d.filePath("p")));
    }
    void looseRootFiles() {
        QTemporaryDir d;
        project(d);
        ProjectFiles files(d.path());
        put(d.filePath("1.txt"), "Keep me");
        Mutation out(Action::Move, {one});
        out.parent = ProjectFiles::otherRoot;
        QCOMPARE(run(files, out).selected, QStringList{"1-2.txt"});
        QCOMPARE(read(d.filePath("1.txt")), "Keep me");
        QCOMPARE(read(d.filePath("1-2.txt")), "Some words.");
        QVERIFY(!QFileInfo::exists(d.filePath("other-files")));
        Mutation rename(Action::Rename, {"1-2.txt"});
        for (auto name : {"build", "assets", "dedication.txt", "structure.toml", ".git",
                          ".rustaaja-gui", "Export-Profiles"}) {
            rename.name = name;
            QVERIFY(!Structure(files).apply(rename).committed);
        }
        rename.name = "loose.txt";
        run(files, rename);
        Mutation remove(Action::Remove, {"loose.txt"});
        remove.confirmed = true;
        run(files, remove);
        QVERIFY(!QFileInfo::exists(d.filePath("loose.txt")));
        QCOMPARE(read(d.filePath("1.txt")), "Keep me");
        remove.paths = {ProjectFiles::otherRoot};
        QVERIFY(!Structure(files).apply(remove).committed);
    }
    void otherFiles() {
        QTemporaryDir d;
        project(d);
        ProjectFiles f(d.path());
        Mutation m(Action::Move, {two});
        m.parent = ProjectFiles::otherRoot;
        run(f, m);
        QCOMPARE(read(d.filePath("2.txt")), "Some words.");
        QVERIFY(!Catalog(f).registered.contains(two));
        m.paths = {"2.txt"};
        m.parent = ch;
        QVERIFY(!Structure(f).apply(m).committed);
        m.confirmed = true;
        run(f, m);
        QVERIFY(!Catalog(f).registered[two].enabled);
        QCOMPARE(Catalog(f).registered[two].separator, "rule");
        m = Mutation(Action::Folder);
        m.parent = ProjectFiles::otherRoot;
        m.name = "draft";
        run(f, m);
        m = Mutation(Action::Text);
        m.parent = "draft";
        m.name = "new.md";
        run(f, m);
        QVERIFY(QFileInfo::exists(d.filePath("draft/new.md")));
        put(d.filePath(ch + "/extra.txt"), "extra");
        m = Mutation(Action::Move, {ch + "/extra.txt"});
        m.parent = ch;
        m.confirmed = true;
        run(f, m);
        QVERIFY(Catalog(f).registered.contains(ch + "/extra.txt"));
    }
    void sessionAcrossMutations() {
        QTemporaryDir d;
        project(d);
        ProjectFiles files(d.path());
        Documents docs(files);
        auto save = [&] {
            QVERIFY(docs.sync(true, [](auto &, auto &) { return Decision::Cancel; }).ok());
        };
        // A disabled scene is still authored text.
        docs.load(two, files.read(two, 100), true);
        QVERIFY(docs.edit(two, 0, 0, "More "));
        QCOMPARE(docs.sessionWords(), 1);
        save();
        docs.remap(run(files, Mutation(Action::Disable, {p})));
        docs.remap(run(files, Mutation(Action::Enable, {p})));
        QVERIFY(!Catalog(files).registered[two].active);
        QCOMPARE(docs.sessionWords(), 1);
        Mutation rename(Action::Rename, {two});
        rename.name = "edited.txt";
        auto result = run(files, rename);
        docs.remap(result);
        auto path = result.selected.first();
        QVERIFY(docs.undo(path));
        QCOMPARE(docs.sessionWords(), 0);
        QVERIFY(docs.undo(path, true));
        QCOMPARE(docs.sessionWords(), 1);
        save();
        Mutation remove(Action::Remove, {path});
        remove.confirmed = true;
        docs.remap(run(files, remove));
        QCOMPARE(docs.sessionWords(), -2);
        QVERIFY(!docs.undo(path));
        QCOMPARE(Documents(files).sessionWords(), 0);
    }
    void deletion() {
        QTemporaryDir d;
        project(d);
        ProjectFiles f(d.path());
        Mutation m(Action::Remove, {ch, one});
        QVERIFY(!Structure(f).apply(m).committed);
        QVERIFY(QFileInfo::exists(d.filePath(one)));
        m.confirmed = true;
        auto r = run(f, m);
        QCOMPARE(r.deletedWords, 6);
        QVERIFY(!QFileInfo::exists(d.filePath(ch)));
        QVERIFY(Catalog(f).registered.contains(p));
        QVERIFY(!Catalog(f).registered.contains(one));
        m.paths = {p, "manuscript/q"};
        run(f, m);
        QVERIFY(Catalog(f).hasStructure);
        QVERIFY(Catalog(f).registered.empty());
    }
    void rollback() {
        QTemporaryDir d;
        project(d);
        ProjectFiles f(d.path(), [](auto) { return "Injected manifest failure"; });
        Mutation m(Action::Move, {one, two});
        m.parent = next;
        auto r = Structure(f).apply(m);
        QVERIFY(r.error.contains("Injected"));
        QVERIFY(!r.committed && !r.unsafe);
        QCOMPARE(read(d.filePath(one)), "Some words.");
        QCOMPARE(read(d.filePath(two)), "Some words.");
        QVERIFY(!QFileInfo::exists(d.filePath(next + "/1.txt")));
        m = Mutation(Action::Remove, {p});
        m.confirmed = true;
        QVERIFY(!Structure(f).apply(m).committed);
        QCOMPARE(read(d.filePath(one)), "Some words.");
        m = Mutation(Action::Scene);
        m.parent = ch;
        m.name = "new.txt";
        QVERIFY(!Structure(f).apply(m).committed);
        QVERIFY(!QFileInfo::exists(d.filePath(ch + "/new.txt")));
        QCOMPARE(read(d.filePath("structure.toml")), manifest);
    }
    void unsafe() {
        QTemporaryDir d;
        project(d);
        ProjectFiles f(d.path());
        Mutation m(Action::Rename, {one});
        for (auto name :
             {"../file.txt", "/oops", "foo/bar.txt", "2.txt", "bad.md", ".git", "a\\b.txt"}) {
            m.name = name;
            QVERIFY2(!Structure(f).apply(m).committed, name);
        }
        m.name = "OTHER.txt";
        put(d.filePath(ch + "/other.txt"), "kept");
        QVERIFY(!Structure(f).apply(m).committed);
        m.name = "renamed.txt";
        auto stale = Structure(f);
        put(d.filePath(one), "changed");
        QVERIFY(!stale.apply(m).committed);
        auto staleManifest = Structure(f);
        put(d.filePath("structure.toml"), manifest + "\n");
        QVERIFY(!staleManifest.apply(m).committed);
        QVERIFY(QFile::link(d.filePath(one), d.filePath(ch + "/link")));
        Mutation move(Action::Move, {ch});
        move.parent = "manuscript/q";
        QVERIFY(!Structure(f).apply(move).committed);
        move.paths = {one, next + "/4.txt"};
        move.parent = ch;
        QVERIFY(!Structure(f).apply(move).committed);
        put(d.filePath("structure.toml"), "unknown=true\n" + manifest);
        QVERIFY(!Structure(f).apply(m).committed);
        QCOMPARE(read(d.filePath(one)), "changed");
    }
    void references() {
        QTemporaryDir d;
        project(d);
        ProjectFiles f(d.path());
        put(d.filePath("assets/images/a.png"), "plate");
        put(d.filePath("assets/images/b.png"), "other");
        put(d.filePath("export-profiles/test.toml"), "[images]\ncover='assets/images/a.png'");
        Mutation m(Action::Rename, {"assets/images/a.png"});
        m.name = "c.png";
        QVERIFY(!Structure(f).apply(m).committed);
        m.paths = {"assets/images/b.png"};
        run(f, m);
        put(d.filePath(two), "[image src=\"assets/images/c.png\"]");
        m = Mutation(Action::Remove, {"assets/images/c.png"});
        m.confirmed = true;
        QVERIFY(!Structure(f).apply(m).committed);
        QCOMPARE(read(d.filePath("assets/images/c.png")), "other");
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
    StructureTest suite;
    return QTest::qExec(&suite, argc, argv);
}
#include "structure.moc"
