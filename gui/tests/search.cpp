#include "app/browser.h"
#include "app/window.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QtTest>
using namespace rustaaja;
namespace {
const QString a = "manuscript/p/c/a.txt", b = "manuscript/p/c/b.txt",
              otherFile = "other-files/n.txt", extra = "manuscript/p/c/loose.txt";
void put(QString path, QByteArray bytes) {
    QVERIFY(QDir().mkpath(QFileInfo(path).path()));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    QCOMPARE(file.write(bytes), bytes.size());
}
void project(const QTemporaryDir &d, QByteArray text = "Word word") {
    put(d.filePath("book.toml"),
        "schema_version=1\n[book]\ntitle='Word'\nauthor='Writer'\nlanguage='en'");
    put(d.filePath("markup.toml"),
        "[tags.voice]\nkind='inline'\n[tags.emphasis]\nkind='inline'\n[tags.quote]\nkind='block'");
    put(d.filePath("structure.toml"),
        "[[parts]]\ndirectory='p'\ntitle='P'\n[[parts.chapters]]\ndirectory='c'\nscenes=['a.txt',{"
        "file='b.txt',enabled=false},'broken.txt']\n[[backmatter]]\ndirectory='end'\ntitle='End'"
        "\nscenes=['z.txt']");
    put(d.filePath(a), text);
    put(d.filePath(b), "[voice]Word[/voice]");
    put(d.filePath("manuscript/p/c/broken.txt"), "[voice]Word");
    put(d.filePath(extra), "Word");
    put(d.filePath(otherFile), "[voice]Word");
    put(d.filePath("notes/draft.txt"), "Word");
    put(d.filePath("outline.md"), "Word");
    put(d.filePath("build/ignored.txt"), "Word");
    put(d.filePath("other-files/binary"), QByteArray(2, char(0xff)));
    put(d.filePath("assets/x.txt"), "Word");
    put(d.filePath("dedication.txt"), "Word");
    put(d.filePath("backmatter/end/z.txt"), "Word");
}
Search scan(Browser &browser, Query q) {
    auto s = browser.snapshot(q);
    s.run();
    return s;
}
QString change(Browser &browser, const Search &s, QString replacement, int single = -1) {
    QString error;
    QStringList done;
    auto changes = s.plan(replacement, single, error);
    if (!error.isEmpty())
        return error;
    return s.apply(browser.projectFiles(), browser.documents, changes, done);
}
} // namespace
class SearchTest : public QObject {
    Q_OBJECT
  private slots:
    void boundaries() {
        QTemporaryDir d;
        project(d, "[voice]a [emphasis]b[/emphasis][emphasis]c[/emphasis][/voice]\r\n\\...🙂\r\n");
        Preview preview;
        Browser tree(d.path(), &preview);
        auto &docs = tree.documents;
        QCOMPARE(scan(tree, {"."}).hits.size(), 0);
        auto s = scan(tree, {"a"});
        QCOMPARE(change(tree, s, "A"), QString());
        auto file = docs.find(a);
        QCOMPARE(file->bytes,
                 "[voice]A [emphasis]b[/emphasis][emphasis]c[/emphasis][/voice]\r\n\\...🙂\r\n");
        QCOMPARE(change(tree, scan(tree, {"..."}), "[x]"), QString());
        QVERIFY(file->bytes.endsWith("\\[x\\]🙂\r\n"));
        QCOMPARE(change(tree, scan(tree, {"🙂"}), "🙃"), QString());
        QVERIFY(file->bytes.endsWith("\\[x\\]🙃\r\n"));
        QCOMPARE(change(tree, scan(tree, {"bc"}), "text"), QString());
        QVERIFY(file->bytes.startsWith("[voice]A [emphasis]text[/emphasis][/voice]"));
        while (!file->undo.empty())
            QVERIFY(docs.undo(a));
        QVERIFY(!file->dirty());
    }
    void publicNovel() {
        QTemporaryDir d;
        ProjectFiles example(QDir(EXAMPLES "/wanderers-journal-2").canonicalPath());
        auto inventory = example.scan();
        for (auto i = inventory.entries.cbegin(); i != inventory.entries.cend(); ++i) {
            if (i->type != Entry::File || i.key().startsWith("assets/"))
                continue;
            QVERIFY(QDir().mkpath(QFileInfo(d.filePath(i.key())).path()));
            QVERIFY(QFile::copy(example.path() + "/" + i.key(), d.filePath(i.key())));
        }
        Preview preview;
        Browser tree(d.path(), &preview);
        Query q{"the"};
        q.whole = q.project = true;
        QElapsedTimer timer;
        timer.start();
        auto s = scan(tree, q);
        auto elapsed = timer.restart();
        QCOMPARE(s.files.size(), 61);
        QCOMPARE(s.skipped, 0);
        QVERIFY(s.hits.size() > 500);
        QString error;
        auto edits = s.plan("[the]", -1, error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QVERIFY(edits.size() > 10);
        qInfo() << "Project search (ms)" << elapsed << "plan (ms)" << timer.restart() << "matches"
                << s.hits.size() << "files changed" << edits.size();
        QStringList completed;
        QCOMPARE(s.apply(tree.projectFiles(), tree.documents, edits, completed), QString());
        qInfo() << "Revision checks and buffer changes (ms)" << timer.elapsed();
        QCOMPARE(completed.size(), edits.size());
        tree.documents.rememberReplacement(completed);
        QCOMPARE(tree.documents.undoReplacement(), QString());
        for (auto &path : completed)
            QVERIFY(!tree.documents.find(path)->dirty());
        QCOMPARE(tree.documents.sessionWords(), 0);
    }
    void projectNavigation() {
        QTemporaryDir d;
        project(d);
        Window w(d.filePath("missing"));
        QVERIFY(w.openProject(d.path()));
        auto e = w.findChild<RawEdit *>();
        QVERIFY(e->mode(false));
        auto dialog = w.findChild<QDialog *>("findDialog");
        for (auto action : w.findChildren<QAction *>())
            if (action->shortcut() == QKeySequence("Ctrl+F"))
                action->trigger();
        dialog->findChild<QComboBox *>("searchScope")->setCurrentIndex(1);
        auto term = dialog->findChild<QLineEdit *>("findText");
        term->setText("word");
        QTest::keyClick(term, Qt::Key_Return);
        auto list = dialog->findChild<QListView *>();
        QTRY_COMPARE(list->model()->rowCount(), 6);
        for (auto path : {b, QString("manuscript/p/c/broken.txt")}) {
            auto rows = list->model()->match(list->model()->index(0, 0), Qt::DisplayRole, path, 1,
                                             Qt::MatchContains);
            QCOMPARE(rows.size(), 1);
            list->clicked(rows.first());
            QCOMPARE(e->filename(), path);
            QCOMPARE(e->isFormatted(), path == b);
            if (path == b)
                QCOMPARE(e->textCursor().selectedText(), "Word");
            else
                QCOMPARE(e->toPlainText(), "[voice]Word");
        }
        QVERIFY(w.close());
    }
    void stalePreview() {
        QTemporaryDir d;
        project(d);
        Window w(d.filePath("missing"));
        QVERIFY(w.openProject(d.path()));
        auto dialog = w.findChild<QDialog *>("findDialog");
        for (auto a : w.findChildren<QAction *>())
            if (a->shortcut() == QKeySequence("Ctrl+H"))
                a->trigger();
        dialog->findChild<QComboBox *>("searchScope")->setCurrentIndex(1);
        dialog->findChild<QLineEdit *>("findText")->setText("word");
        dialog->findChild<QLineEdit *>("replaceText")->setText("stale");
        QTimer external;
        connect(&external, &QTimer::timeout, dialog, [&] {
            auto box = dialog->findChild<QDialog *>();
            if (!box || !box->isVisible())
                return;
            external.stop();
            put(d.filePath(b), "New contents");
            box->accept();
        });
        external.start(10);
        dialog->findChild<QPushButton *>("replaceAll")->click();
        auto status = dialog->findChild<QLabel *>("searchStatus");
        QTRY_VERIFY(status->text().contains("changed"));
        QCOMPARE(w.findChild<RawEdit *>()->toPlainText(), "Word word");
        QVERIFY(!w.windowTitle().endsWith('*'));
        QVERIFY(w.close());
        ProjectFiles disk(d.path());
        QCOMPARE(disk.read(b, 100).bytes, "New contents");
    }
    void init() { QSettings().clear(); }
    void unicode() {
        QTemporaryDir d;
        project(d, "Straße STRASSE street Σς ΣΣ 🙂 é cat cats cat’s CAT\r\ncat");
        Preview preview;
        Browser tree(d.path(), &preview);
        auto s = scan(tree, {"strasse"});
        QCOMPARE(s.hits.size(), 2);
        QCOMPARE(s.hits[0].end, 6);
        QCOMPARE(scan(tree, {"strasse", true}).hits.size(), 0);
        QCOMPARE(scan(tree, {"ΣΣ"}).hits.size(), 2);
        QCOMPARE(scan(tree, {"🙂"}).hits.size(), 1);
        QCOMPARE(scan(tree, {"e", false, true}).hits.size(), 0);
        QCOMPARE(scan(tree, {"é"}).hits.size(), 1);
        auto cat = scan(tree, {"cat", false, true});
        QCOMPARE(cat.hits.size(), 3);
        QCOMPARE(cat.hits.last().line, 2);
        QCOMPARE(change(tree, s, "路"), QString());
        auto file = tree.documents.find(a);
        QVERIFY(file->bytes.startsWith("路 路 street"));
        QVERIFY(file->bytes.endsWith("\r\ncat"));
        QVERIFY(tree.documents.undo(a));
        QVERIFY(!file->dirty());
    }
    void nested() {
        QTemporaryDir d;
        project(d,
                "[quote]\r\n[voice]Old [emphasis]red[/emphasis] fox[/voice] in [voice]red[/voice] "
                "fox.\r\n[/quote]\r\n[image src=\"assets/images/red.png\" alt=\"red fox\" /]");
        Preview preview;
        Browser tree(d.path(), &preview);
        QCOMPARE(scan(tree, {"voice"}).hits.size(), 0);
        QCOMPARE(scan(tree, {"red.png"}).hits.size(), 0);
        auto s = scan(tree, {"red fox"});
        QCOMPARE(s.hits.size(), 2);
        QCOMPARE(s.hits.first().line, 2);
        QCOMPARE(change(tree, s, "[x] \\"), QString());
        auto file = tree.documents.find(a);
        QCOMPARE(file->bytes,
                 "[quote]\r\n[voice]Old \\[x\\] \\\\[/voice] in \\[x\\] "
                 "\\\\.\r\n[/quote]\r\n[image src=\"assets/images/red.png\" alt=\"red fox\" /]");
        QCOMPARE(file->undo.size(), 1);
        QVERIFY(tree.documents.undo(a));
        auto inner = scan(tree, {"red"});
        QCOMPARE(change(tree, inner, "green", 0), QString());
        QVERIFY(file->bytes.contains("[voice]Old [emphasis]green[/emphasis] fox[/voice]"));
    }
    void repeating() {
        QTemporaryDir d;
        project(d, "[voice]aaaa[/voice] \\[x\\] [emphasis]aa[/emphasis]");
        Preview preview;
        Browser tree(d.path(), &preview);
        auto s = scan(tree, {"aa"});
        QCOMPARE(s.hits.size(), 3);
        QCOMPARE(change(tree, s, "é"), QString());
        auto file = tree.documents.find(a);
        QCOMPARE(file->bytes, "[voice]éé[/voice] \\[x\\] [emphasis]é[/emphasis]");
        QCOMPARE(change(tree, scan(tree, {"[x]"}), "[voice]"), QString());
        QVERIFY(file->bytes.contains("\\[voice\\]"));
        QCOMPARE(change(tree, scan(tree, {"é"}), ""), QString());
        QCOMPARE(file->bytes, " \\[voice\\] ");
    }
    void scope() {
        QTemporaryDir d;
        project(d);
        Preview preview;
        Browser tree(d.path(), &preview);
        QVERIFY(preview.source->replace("Word "));
        QVERIFY(preview.source->mode(false));
        Query q{"word"};
        q.project = true;
        auto s = scan(tree, q);
        QCOMPARE(s.hits.size() - s.skipped, 6);
        QCOMPARE(s.skipped, 1);
        QCOMPARE(s.files.size(), 5);
        QCOMPARE(change(tree, s, "two words"), QString());
        auto &docs = tree.documents;
        QVERIFY(!docs.find(otherFile));
        QVERIFY(!docs.find(extra));
        QCOMPARE(docs.find(b)->bytes, "[voice]two words[/voice]");
        QCOMPARE(docs.sessionWords(), 7);
        QCOMPARE(tree.projectFiles().read(a, 100).bytes, "Word word");
        for (auto path : {a, b, QString("dedication.txt"), QString("backmatter/end/z.txt")})
            QVERIFY(docs.undo(path));
        QCOMPARE(docs.sessionWords(), 1);
        QCOMPARE(docs.find(a)->bytes, "Word Word word");
        q.otherFiles = q.extras = true;
        auto opt = scan(tree, q);
        QCOMPARE(opt.skipped, 2);
        QCOMPARE(opt.hits.size() - opt.skipped, 10);
        QCOMPARE(change(tree, opt, "[x]"), QString());
        QCOMPARE(docs.find(otherFile)->bytes, "[voice][x]");
        QCOMPARE(docs.find("outline.md")->bytes, "[x]");
        QCOMPARE(docs.find("notes/draft.txt")->bytes, "[x]");
        QVERIFY(!docs.find("build/ignored.txt"));
        QCOMPARE(docs.find(extra)->bytes, "[x]");
        QVERIFY(!docs.find("assets/x.txt"));
    }
    void raw() {
        QTemporaryDir d;
        project(d, "[voice]word[/voice]\r\n");
        Preview preview;
        Browser tree(d.path(), &preview);
        QVERIFY(preview.source->mode(false));
        auto s = scan(tree, {"[voice]"});
        QCOMPARE(s.hits.size(), 1);
        Query projectQuery{"[voice]"};
        projectQuery.project = true;
        auto full = scan(tree, projectQuery);
        QCOMPARE(full.hits.size(), full.skipped);
        QString error;
        auto edits = s.plan("[broken]", -1, error);
        QCOMPARE(edits.size(), 1);
        QVERIFY(!edits[0].warning.isEmpty());
        QCOMPARE(change(tree, s, "[broken]"), QString());
        QCOMPARE(tree.documents.find(a)->bytes, "[broken]word[/voice]\r\n");
    }
    void stale() {
        QTemporaryDir d;
        project(d);
        Preview preview;
        Browser tree(d.path(), &preview);
        Query q{"word"};
        q.project = true;
        auto s = scan(tree, q);
        QVERIFY(preview.source->replace("X"));
        QVERIFY(!change(tree, s, "x").isEmpty());
        QVERIFY(!tree.documents.find("dedication.txt"));
        preview.source->history(false);
        QVERIFY(!change(tree, s, "x").isEmpty());
        auto fresh = scan(tree, q);
        put(d.filePath(b), "external");
        QVERIFY(change(tree, fresh, "x").contains(b));
        QVERIFY(tree.documents.dirty().empty());
        QVERIFY(QFile::rename(d.filePath(a), d.filePath(a + ".moved")));
        QVERIFY(!change(tree, fresh, "x").isEmpty());
        QVERIFY(tree.documents.dirty().empty());
    }
    void batchHistory() {
        QTemporaryDir d;
        project(d);
        Preview preview;
        Browser tree(d.path(), &preview);
        auto &docs = tree.documents;
        Query q{"word"};
        q.project = true;
        auto batch = [&] {
            auto s = scan(tree, q);
            QString error;
            QStringList done;
            auto edits = s.plan("two words", -1, error);
            QVERIFY(error.isEmpty());
            QCOMPARE(s.apply(tree.projectFiles(), docs, edits, done), QString());
            QCOMPARE(done.size(), 4);
            docs.rememberReplacement(done);
            QVERIFY(docs.canUndoReplacement());
        };
        auto cancel = [](auto &, auto &) { return Decision::Cancel; };
        batch();
        QCOMPARE(docs.sessionWords(), 5);
        QVERIFY(docs.sync(true, cancel).ok());
        tree.reload();
        QVERIFY(tree.reveal(otherFile));
        QCOMPARE(docs.undoReplacement(), QString());
        QCOMPARE(docs.find(b)->bytes, "[voice]Word[/voice]");
        QCOMPARE(docs.sessionWords(), 0);
        QVERIFY(!docs.canUndoReplacement());
        QVERIFY(docs.sync(true, cancel).ok());
        tree.reload();
        batch();
        QVERIFY(docs.edit(otherFile, 0, 0, "x", true));
        QVERIFY(!docs.canUndoReplacement());
        QVERIFY(docs.undo(otherFile));
        QVERIFY(!docs.undoReplacement().isEmpty());
        QCOMPARE(docs.find(a)->bytes, "two words two words");
        QVERIFY(docs.undo(a));
        QVERIFY(docs.undo(b));
        QVERIFY(docs.undo("dedication.txt"));
        QVERIFY(docs.undo("backmatter/end/z.txt"));
        batch();
        QVERIFY(docs.undo(a));
        QVERIFY(docs.undo(a, true));
        QVERIFY(!docs.canUndoReplacement());
    }
    void staleBatch() {
        QTemporaryDir d;
        project(d);
        Preview preview;
        Browser tree(d.path(), &preview);
        auto &docs = tree.documents;
        Query q{"word"};
        q.project = true;
        auto s = scan(tree, q);
        QString error;
        QStringList done;
        auto changes = s.plan("new", -1, error);
        QCOMPARE(s.apply(tree.projectFiles(), docs, changes, done), QString());
        docs.rememberReplacement(done);
        put(d.filePath(b), "external");
        QVERIFY(docs.undoReplacement().contains(b));
        QCOMPARE(docs.find(a)->bytes, "new new");
        QCOMPARE(docs.find(b)->bytes, "[voice]new[/voice]");
        docs.limits(1, 1);
        QVERIFY(!docs.canUndoReplacement());
    }
    void unsafe() {
        QTemporaryDir d;
        project(d, "[quote]\nWord\n[/quote]");
        Preview preview;
        Browser tree(d.path(), &preview);
        Query q{"word"};
        q.project = true;
        auto s = scan(tree, q);
        QVERIFY(!change(tree, s, "").isEmpty());
        QVERIFY(tree.documents.dirty().empty());
        tree.documents.limits(10, 1);
        QVERIFY(!change(tree, s, "change").isEmpty());
        QVERIFY(tree.documents.dirty().empty());
    }
    void dialog() {
        QTemporaryDir d;
        project(d);
        Window w(d.filePath("missing"));
        QVERIFY(w.openProject(d.path()));
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        auto editor = w.findChild<RawEdit *>();
        QVERIFY(editor);
        auto dialog = w.findChild<QDialog *>("findDialog");
        QVERIFY(dialog);
        editor->setFocus();
        auto shortcut = [&](Qt::Key key) {
            if (qEnvironmentVariableIsSet("RUSTAAJA_TEST_NO_SEAT")) {
                for (auto action : w.findChildren<QAction *>())
                    if (action->shortcut() == QKeySequence(Qt::CTRL | key)) {
                        action->trigger();
                        return;
                    }
                QFAIL("Shortcut missing");
            }
            if (!w.isActiveWindow())
                QApplication::setActiveWindow(&w);
            QVERIFY(w.isActiveWindow());
            QTest::keyClick(editor, key, Qt::ControlModifier);
        };
        shortcut(Qt::Key_F);
        QTRY_VERIFY(dialog->isVisible());
        QVERIFY(!dialog->isModal());
        auto term = dialog->findChild<QLineEdit *>("findText");
        auto value = dialog->findChild<QLineEdit *>("replaceText");
        QVERIFY(!value->isVisible());
        term->setText("word");
        QTest::keyClick(term, Qt::Key_Return);
        QTRY_COMPARE(editor->textCursor().selectedText(), "Word");
        for (auto button : dialog->findChildren<QPushButton *>())
            if (button->text() == "Previous")
                button->click();
        QCOMPARE(editor->textCursor().selectedText(), "word");
        dialog->hide();
        w.activateWindow();
        editor->setFocus();
        shortcut(Qt::Key_H);
        QTRY_VERIFY(value->isVisible());
        term->setText("word");
        value->setText("new");
        QTest::keyClick(term, Qt::Key_Return);
        QTRY_COMPARE(editor->textCursor().selectedText(), "Word");
        dialog->findChild<QPushButton *>("replaceOne")->click();
        QTRY_COMPARE(editor->toPlainText(), "new word");
        dialog->findChild<QComboBox *>("searchScope")->setCurrentIndex(1);
        const auto options = dialog->findChildren<QCheckBox *>();
        QVERIFY(std::any_of(options.begin(), options.end(), [](auto box) {
            return box->isVisible() && box->text() == "Other files";
        }));
        auto all = dialog->findChild<QPushButton *>("replaceAll");
        auto status = dialog->findChild<QLabel *>("searchStatus");
        for (bool approve : {false, true}) {
            bool inspected = false;
            QTimer answer;
            connect(&answer, &QTimer::timeout, dialog, [&] {
                auto confirm = dialog->findChild<QDialog *>();
                if (!confirm || !confirm->isVisible())
                    return;
                auto preview = confirm->findChild<QPlainTextEdit *>();
                inspected = preview && preview->toPlainText().contains("1   " + b) &&
                            preview->toPlainText().contains("Skipped") &&
                            !preview->toPlainText().contains(otherFile);
                answer.stop();
                if (approve)
                    confirm->accept();
                else
                    confirm->reject();
            });
            answer.start(10);
            all->click();
            QTRY_VERIFY(inspected);
            if (!approve)
                QCOMPARE(editor->toPlainText(), "new word");
        }
        QTRY_COMPARE(editor->toPlainText(), "new new");
        QVERIFY(status->text().contains("4 files"));
        auto undo = dialog->findChild<QPushButton *>("undoProjectReplacement");
        QVERIFY(undo->isEnabled());
        dialog->hide();
        shortcut(Qt::Key_H);
        QTRY_VERIFY(undo->isVisible());
        undo->click();
        QCOMPARE(editor->toPlainText(), "new word");
        QVERIFY(!undo->isEnabled());
        editor->history(false);
        QCOMPARE(editor->toPlainText(), "Word word");
        QVERIFY(w.close());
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
    SearchTest suite;
    return QTest::qExec(&suite, argc, argv);
}
#include "search.moc"
