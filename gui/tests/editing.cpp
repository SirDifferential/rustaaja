#include "app/browser.h"
#include "app/window.h"
#include "app/wordcount.h"
#include <QClipboard>
#include <QInputMethodEvent>
#include <QLabel>
#include <QMessageBox>
#include <QMimeData>
#include <QPushButton>
#include <QSettings>
#include <QStatusBar>
#include <QtTest>
#include <sys/stat.h>
#include <unistd.h>
using namespace rustaaja;
namespace {
const QString scene = "manuscript/one/ch/a.txt";
const QString other = "manuscript/one/ch/b.txt";
const QString stats = ".rustaaja-gui/stats.toml";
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
void project(const QTemporaryDir &d) {
    put(d.filePath("book.toml"),
        "schema_version=1\n[book]\ntitle='Test'\nauthor='Writer'\nlanguage='en'");
    put(d.filePath("markup.toml"), "[tags]");
    put(d.filePath("structure.toml"), "[[parts]]\ndirectory='one'\ntitle='One'\n[[parts.chapters]]"
                                      "\ndirectory='ch'\nscenes=['a.txt','b.txt']");
    put(d.filePath(scene), "First");
    put(d.filePath(other), "Second");
    put(d.filePath("other-files/n.txt"), "Draft");
}
auto cancel = [](auto &, auto &) { return Decision::Cancel; };
auto discard = [](auto &, auto &) { return Decision::Discard; };
auto overwrite = [](auto &, auto &) { return Decision::Overwrite; };
void clickButton(QString name) {
    auto box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
    QVERIFY(box);
    for (auto button : box->buttons())
        if (button->text().remove('&') == name) {
            button->click();
            return;
        }
    box->reject();
    QFAIL("Button missing");
}
void open(Window &w, QString path) {
    auto tree = w.findChild<QTreeView *>();
    auto model = tree->model();
    auto index = model
                     ->match(model->index(0, 0), Browser::Path, path, 1,
                             Qt::MatchExactly | Qt::MatchRecursive)
                     .value(0);
    QVERIFY(index.isValid());
    tree->setCurrentIndex(index);
    tree->activated(index);
}
} // namespace
class EditingTest : public QObject {
    Q_OBJECT
  private slots:
    void init() { QSettings().clear(); }
    void zoom() {
        QTemporaryDir d;
        project(d);
        Window w(d.filePath("missing"));
        QVERIFY(w.openProject(d.path()));
        auto e = w.findChild<RawEdit *>();
        QSignalSpy edits(e, &RawEdit::edited);
        auto size = [e] { return e->document()->defaultFont().pointSize(); };
        auto wheel = [e](int amount) {
            QWheelEvent event({}, {}, {}, QPoint(0, amount), Qt::NoButton, Qt::ControlModifier,
                              Qt::NoScrollPhase, false);
            QApplication::sendEvent(e->viewport(), &event);
            QVERIFY(event.isAccepted());
        };
        int initial = size();
        QVERIFY(e->isFormatted());
        e->selectAll();
        QTest::keyClick(e, Qt::Key_Plus, Qt::ControlModifier | Qt::ShiftModifier);
        QCOMPARE(size(), initial + 1);
        QCOMPARE(e->textCursor().selectedText(), "First");
        wheel(60);
        wheel(60);
        QCOMPARE(size(), initial + 2);
        QTest::keyRelease(e, Qt::Key_Control);
        open(w, other);
        QCOMPARE(size(), initial + 2);
        QVERIFY(e->mode(false));
        wheel(-120);
        QCOMPARE(QSettings().value("preferences/zoomSteps").toInt(), 1);
        QCOMPARE(size(), initial + 1);
        QTest::keyClick(e, Qt::Key_Minus, Qt::ControlModifier);
        QCOMPARE(size(), initial);
        QCOMPARE(e->toPlainText(), "Second");
        QCOMPARE(edits.size(), 0);
        QVERIFY(w.close());
        QCOMPARE(read(d.filePath(scene)), "First");
        QCOMPARE(read(d.filePath(other)), "Second");
    }
    void rememberZoom() {
        QTemporaryDir d;
        project(d);
        int initial;
        {
            Window w(d.filePath("missing"));
            QVERIFY(w.openProject(d.path()));
            auto editor = w.findChild<RawEdit *>();
            initial = editor->document()->defaultFont().pointSize();
            QTest::keyClick(editor, Qt::Key_Plus, Qt::ControlModifier);
            QVERIFY(w.close());
        }
        Window reopened(d.filePath("missing"));
        QVERIFY(reopened.openProject(d.path()));
        auto editor = reopened.findChild<RawEdit *>();
        QCOMPARE(editor->document()->defaultFont().pointSize(), initial + 1);
        QString warning;
        QCOMPARE(Settings::load(warning).size, initial);
        QVERIFY(warning.isEmpty());
        QVERIFY(reopened.close());
        QCOMPARE(read(d.filePath(scene)), "First");
    }
    void readCapacity() {
        QTemporaryDir d;
        project(d);
        ProjectFiles files(d.path());
        for (auto limit : {8388608, 67108864}) {
            auto data = files.read(scene, limit);
            QCOMPARE(data.bytes, "First");
            // A cached five-byte scene must not retain the entire reader budget.
            QVERIFY2(data.bytes.capacity() < 4096,
                     qPrintable(QString::number(data.bytes.capacity())));
        }
        QVERIFY(!files.read(scene, 4).error.isEmpty());
        QCOMPARE(files.read(scene, 5).bytes, "First");
        put(d.filePath(scene), {});
        auto empty = files.read(scene, 0);
        QVERIFY(!empty.missing && empty.error.isEmpty() && empty.bytes.isEmpty());
    }
    void atomic() {
        QTemporaryDir d;
        project(d);
        bool fail = true;
        ProjectFiles files(d.path(), [&](QString path) -> QString {
            return fail && path == scene ? "Injected disk failure" : QString();
        });
        Documents docs(files);
        auto a = d.filePath(scene);
        QCOMPARE(::chmod(QFile::encodeName(a), 0640), 0);
        for (auto &path : {scene, other}) {
            docs.load(path, files.read(path, 1024), true);
            QVERIFY(docs.edit(path, 0, 0, "More "));
        }
        QCOMPARE(docs.todayWords(), 2);
        auto report = docs.sync(true, cancel);
        QCOMPARE(report.saved, QStringList{other});
        QVERIFY(report.errors.join(" ").contains("Injected"));
        QCOMPARE(read(a), "First");
        QCOMPARE(read(d.filePath(other)), "More Second");
        QCOMPARE(docs.dirty(), QStringList{scene});
        QCOMPARE(docs.todayWords(), 2);
        fail = false;
        auto retry = docs.sync(true, cancel);
        QVERIFY2(retry.ok(), qPrintable(retry.errors.join(" ")));
        QCOMPARE(read(a), "More First");
        struct stat st {};
        QCOMPARE(::stat(QFile::encodeName(a), &st), 0);
        QCOMPARE(st.st_mode & 0777, 0640);
        QVERIFY(docs.sync(true, cancel).saved.isEmpty());
        QVERIFY(docs.undo(scene));
        QCOMPARE(docs.todayWords(), 1);
        QVERIFY(docs.undo(scene, true));
        QVERIFY(docs.dirty().isEmpty());
        QVERIFY(QDir(QFileInfo(a).path())
                    .entryList({".rustaaja-*"}, QDir::Files | QDir::Hidden)
                    .isEmpty());
    }
    void race() {
        QTemporaryDir d;
        project(d);
        auto path = d.filePath(scene);
        ProjectFiles files(d.path(), [&](QString) {
            put(path, "Other");
            return QString();
        });
        auto disk = files.read(scene, 100);
        QVERIFY(!files.write(scene, "mine", disk).isEmpty());
        QCOMPARE(read(path), "Other");
        ProjectFiles normal(d.path());
        auto expected = normal.read(other, 100);
        QVERIFY(QFile::remove(d.filePath(other)));
        QVERIFY(QFile::link(path, d.filePath(other)));
        QVERIFY(!normal.write(other, "mine", expected).isEmpty());
        QCOMPARE(read(path), "Other");
    }
    void conflicts() {
        QTemporaryDir d;
        project(d);
        ProjectFiles files(d.path());
        Documents docs(files);
        auto &b = docs.load(scene, files.read(scene, 100), true);
        auto path = d.filePath(scene);
        QVERIFY(docs.edit(scene, 0, 0, "New "));
        put(path, "Third");
        QVERIFY(docs.sync(false, cancel).cancelled);
        QCOMPARE(b.bytes, "New First");
        QVERIFY(!docs.sync(false, overwrite).cancelled);
        QCOMPARE(read(path), "Third");
        QVERIFY(docs.sync(true, overwrite).ok());
        QCOMPARE(read(path), "New First");
        put(path, "Elsewhere");
        QCOMPARE(docs.sync(false, cancel).reloaded.size(), 1);
        QCOMPARE(b.bytes, "Elsewhere");
        QVERIFY(!docs.undo(scene));
        QVERIFY(docs.edit(scene, 0, 0, "Big "));
        QVERIFY(QFile::rename(path, d.filePath("moved")));
        QVERIFY(docs.sync(true, cancel).cancelled);
        QVERIFY(!QFile::exists(path));
        QVERIFY(docs.sync(true, overwrite).ok());
        QCOMPARE(read(path), "Big Elsewhere");
        QCOMPARE(read(d.filePath("moved")), "Elsewhere");
        QVERIFY(docs.edit(scene, 0, 0, "More "));
        QVERIFY(QFile::remove(path));
        QVERIFY(docs.sync(true, discard).ok());
        QVERIFY(!docs.find(scene));
        QCOMPARE(docs.todayWords(), 2);
        auto note = QString("other-files/n.txt");
        docs.load(note, files.read(note, 100), false);
        QVERIFY(docs.edit(note, 0, 0, "hello "));
        QCOMPARE(docs.todayWords(), 2);
    }
    void historyLimits() {
        QTemporaryDir d;
        project(d);
        ProjectFiles files(d.path());
        Documents docs(files);
        docs.limits(2, 100000);
        for (auto &path : {scene, other}) {
            auto &b = docs.load(path, files.read(path, 100), true);
            for (int i = 0; i < 3; i++)
                QVERIFY(docs.edit(path, 0, 0, "x"));
            QCOMPARE(b.undo.size(), 2);
        }
        docs.limits(2, sizeof(Change) + 1);
        QVERIFY(!docs.undo(scene));
        QVERIFY(docs.undo(other));
        QVERIFY(!docs.undo(other));
        QVERIFY(docs.undo(other, true));
        docs.limits(2, 1);
        QVERIFY(!docs.undo(other));
        QCOMPARE(docs.find(other)->bytes, "xxxSecond");
    }
    void dailyWords() {
        QTemporaryDir d;
        project(d);
        ProjectFiles files(d.path());
        QDate day(2026, 12, 31);
        auto date = [&] { return day; };
        Documents docs(files, {}, date);
        docs.load(scene, files.read(scene, 1024), true);
        QVERIFY(docs.edit(scene, 0, 0, "One two "));
        QCOMPARE(docs.todayWords(), 2);
        QCOMPARE(docs.committedWords().net, 0);
        day = day.addDays(1);
        // No timer tick between the last edit yesterday and the first today.
        QVERIFY(docs.edit(scene, 0, 0, "Three "));
        QCOMPARE(docs.todayWords(), 1);
        QVERIFY(docs.sync(true, cancel).ok());
        QCOMPARE(docs.todayWords(), 1);
        QVERIFY(docs.undo(scene));
        QCOMPARE(docs.todayWords(), 0);
        QVERIFY(docs.undo(scene));
        QCOMPARE(docs.todayWords(), -2);
        QVERIFY(docs.sync(true, cancel).ok());
        ProjectTime clock(files);
        QVERIFY(clock.checkpoint(docs.committedWords()).isEmpty());
        ProjectTime restored(files);
        QVERIFY(restored.error().isEmpty());
        Documents reopened(files, restored.dailyWords(), date);
        QCOMPARE(reopened.todayWords(), -2);
        day = day.addDays(1);
        QCOMPARE(reopened.todayWords(), 0);
        QCOMPARE(Documents(files, restored.dailyWords(), date).todayWords(), 0);
    }
    void wordCountFormatting() {
        QCOMPARE(formatWordCount(0), "0");
        QCOMPARE(formatWordCount(999), "999");
        QCOMPARE(formatWordCount(1000), "1 000");
        QCOMPARE(formatWordCount(123456), "123 456");
        QCOMPARE(formatWordCount(12345678901LL), "12 345 678 901");
        QCOMPARE(formatWordCount(-123), "-123");
        QCOMPARE(formatWordCount(-1234567), "-1 234 567");
    }
    void cursorStatus() {
        QTemporaryDir d;
        project(d);
        put(d.filePath("markup.toml"), "[tags.verse]\nkind='block'");
        put(d.filePath(scene),
            QByteArray("x\n").repeated(13) + "123456789😀" + QByteArray("\nx").repeated(313));
        put(d.filePath(other), "[verse]\r\nabc\r\n[/verse]\r\ndef");
        Window w(d.filePath("missing"));
        QVERIFY(w.openProject(d.path()));
        auto editor = w.findChild<RawEdit *>();
        auto label = w.statusBar()->findChild<QLabel *>("cursorPosition");
        QVERIFY(editor && label);
        open(w, scene);
        editor->goTo(14);
        editor->moveCursor(QTextCursor::EndOfBlock);
        QCOMPARE(label->text(), "14,11 [327] 4%");
        editor->moveCursor(QTextCursor::End);
        QCOMPARE(label->text(), "327,2 [327] 100%");
        QTest::keyClick(editor, Qt::Key_Return);
        QCOMPARE(label->text(), "328,1 [328] 100%");
        open(w, other);
        QVERIFY(editor->isFormatted());
        editor->goTo(2);
        QCOMPARE(label->text(), "2,1 [4] 50%");
        editor->goTo(4);
        QCOMPARE(label->text(), "4,1 [4] 100%");
        QVERIFY(editor->mode(false));
        editor->goTo(3);
        QCOMPARE(label->text(), "3,1 [4] 75%");
        editor->bind(nullptr, {}, true);
        QVERIFY(label->text().isEmpty());
    }
    void statusCounts() {
        QTemporaryDir d;
        project(d);
        auto manifest = read(d.filePath("structure.toml"));
        manifest.replace("'b.txt'", "{file='b.txt',enabled=false}");
        put(d.filePath("structure.toml"), manifest);
        put(d.filePath("markup.toml"), "[tags.emphasis]\nkind='inline'");
        put(d.filePath(other), "[emphasis]Two words[/emphasis]");
        put(d.filePath("manuscript/unregistered.txt"), QByteArray("word ").repeated(1003));
        put(d.filePath("backmatter/end/thanks.txt"), "Outside");
        put(d.filePath("dedication.txt"), "Outside");
        for (int pass = 0; pass < 2; ++pass) {
            Window w(d.filePath("missing"));
            QVERIFY(w.openProject(d.path()));
            w.resize(1100, 650);
            w.show();
            QVERIFY(QTest::qWaitForWindowExposed(&w));
            auto bar = w.statusBar();
            bar->clearMessage();
            auto total = bar->findChild<QLabel *>("manuscriptWords");
            auto counts = bar->findChild<QLabel *>("documentWords");
            QVERIFY(total && counts);
            QTRY_COMPARE(total->text(),
                         pass ? "Manuscript · 1 007 words" : "Manuscript · 1 006 words");
            if (!pass) {
                auto editor = w.findChild<RawEdit *>();
                QTest::keyClicks(editor, "New ");
                QTRY_COMPARE(total->text(), "Manuscript · 1 007 words");
            }
            QTRY_VERIFY(counts->text().contains("2 words   ·   +1 word today"));
            QTRY_VERIFY_WITH_TIMEOUT(counts->isVisible(), 1000);
            QTRY_VERIFY_WITH_TIMEOUT(qAbs(counts->geometry().center().x() - bar->width() / 2) < 10,
                                     1000);
            QVERIFY(total->geometry().left() < 15);
            QVERIFY(w.close());
        }
    }
    void timer() {
        QTemporaryDir d;
        qint64 now = 100;
        bool fail = true;
        ProjectFiles files(d.path(), [&](auto) { return fail ? "Failure" : QString(); });
        ProjectTime clock(files, [&] { return now; });
        QVERIFY(clock.error().isEmpty());
        now += 1234;
        QCOMPARE(clock.total(), 1234);
        QVERIFY(!clock.checkpoint().isEmpty());
        QVERIFY(!QFileInfo::exists(d.filePath(stats)));
        now += 200;
        fail = false;
        QCOMPARE(clock.checkpoint(), QString());
        now += 777;
        QVERIFY(clock.checkpoint().isEmpty());
        QCOMPARE(clock.total(), 2211);
        ProjectTime resumed(files, [&] { return now; });
        QCOMPARE(resumed.total(), 2211);
        put(d.filePath(stats), "broken = [");
        QVERIFY(!resumed.checkpoint().isEmpty());
        ProjectTime broken(files, [&] { return now; });
        QVERIFY(!broken.error().isEmpty());
        QVERIFY(!broken.checkpoint().isEmpty());
        QCOMPARE(read(d.filePath(stats)), "broken = [");
        QTemporaryDir unsafe;
        QVERIFY(QFile::link(d.path(), unsafe.filePath(".rustaaja-gui")));
        ProjectFiles linked(unsafe.path());
        ProjectTime blocked(linked);
        QVERIFY(!blocked.checkpoint().isEmpty());
        QVERIFY(!QFileInfo::exists(d.filePath("stats.toml")));
    }
    void idleAndReopen() {
        QTemporaryDir d;
        project(d);
        ProjectFiles disk(d.path());
        qint64 first = 0;
        for (int i = 0; i < 2; ++i) {
            Window w(d.filePath("missing"));
            QVERIFY(w.openProject(d.path()));
            w.show();
            QVERIFY(QTest::qWaitForWindowExposed(&w));
            auto e = w.findChild<RawEdit *>();
            QCOMPARE(e->palette().color(QPalette::Base), QColor(Qt::black));
            QCOMPARE(e->palette().color(QPalette::Text), QColor("#90c890"));
            w.showMinimized();
            QElapsedTimer idle;
            idle.start();
            QTest::qWait(90);
            auto elapsed = idle.elapsed();
            QVERIFY(w.close());
            ProjectTime reopened(disk);
            QVERIFY(reopened.error().isEmpty());
            QVERIFY(reopened.total() >= first + elapsed - 2);
            first = reopened.total();
        }
        QCOMPARE(read(d.filePath(scene)), "First");
        QCOMPARE(read(d.filePath(other)), "Second");
        auto bytes = read(d.filePath(stats));
        QVERIFY(bytes.startsWith("version = 1\ntotal_open_ms = "));
        QVERIFY(
            bytes.contains("word_date = \"" + QDate::currentDate().toString(Qt::ISODate).toUtf8()));
        QVERIFY(bytes.contains("net_words = 0\n"));
    }
    void literal() {
        QTemporaryDir d;
        auto path = d.filePath(scene);
        QByteArray original = "A🙂\r\nB é\nLast";
        put(path, original);
        ProjectFiles files(d.path());
        Documents docs(files);
        auto &b = docs.load(scene, files.read(scene, 1024), true);
        struct TestEditor : RawEdit {
            using RawEdit::insertFromMimeData;
        };
        TestEditor e;
        e.bind(&docs, scene, false);
        QVERIFY(e.mode(false));
        e.resize(230, 150);
        e.show();
        QVERIFY(QTest::qWaitForWindowExposed(&e));
        QVERIFY(!b.dirty());
        QVERIFY(!docs.edit(scene, 2, 0, "x"));
        e.goTo(2);
        QTest::keyClicks(&e, "test");
        QCOMPARE(b.bytes, "A🙂\r\ntestB é\nLast");
        QCOMPARE(b.undo.size(), 1);
        QTest::keyClick(&e, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(b.bytes, original);
        QVERIFY(!b.dirty());
        e.goTo(3);
        QTest::keyClick(&e, Qt::Key_Return);
        QCOMPARE(b.bytes, "A🙂\r\nB é\n\r\nLast");
        QInputMethodEvent ime;
        ime.setCommitString("漢字");
        QApplication::sendEvent(&e, &ime);
        QCOMPARE(b.bytes, "A🙂\r\nB é\n\r\n漢字Last");
        auto mime = new QMimeData;
        mime->setText("[tag]🙂[/tag]");
        mime->setHtml("<b>no</b>");
        if (qEnvironmentVariableIsSet("RUSTAAJA_TEST_NO_SEAT")) {
            e.insertFromMimeData(mime);
            delete mime;
        } else {
            QApplication::clipboard()->setMimeData(mime);
            e.paste();
        }
        QCOMPARE(b.bytes, "A🙂\r\nB é\n\r\n漢字[tag]🙂[/tag]Last");
        QCOMPARE(e.document()->toRawText().replace(QChar::ParagraphSeparator, '\n'), b.display());
        QVERIFY(docs.sync(true, cancel).ok());
        QCOMPARE(read(path), b.bytes);
        e.history(false);
        QVERIFY(b.dirty());
        e.history(true);
        QVERIFY(!b.dirty());
    }
    void switching() {
        QTemporaryDir d;
        project(d);
        Window w(d.filePath("missing"));
        QVERIFY(w.openProject(d.path()));
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        auto e = w.findChild<RawEdit *>();
        QVERIFY(e && !e->isReadOnly());
        e->moveCursor(QTextCursor::End);
        QTest::keyClicks(e, " abc");
        QVERIFY(w.windowTitle().endsWith('*'));
        open(w, other);
        QTest::keyClicks(e, "more ");
        open(w, scene);
        QCOMPARE(e->textCursor().position(), 9);
        QCOMPARE(e->toPlainText(), "First abc");
        e->history(false);
        QCOMPARE(e->toPlainText(), "First");
        QVERIFY(w.windowTitle().endsWith('*'));
        e->history(true);
        e->setFocus();
        QTest::keyClick(e, Qt::Key_S, Qt::ControlModifier);
        QTRY_COMPARE(read(d.filePath(scene)), QByteArray("First abc"));
        QCOMPARE(read(d.filePath(other)), "more Second");
        QVERIFY(!w.windowTitle().endsWith('*'));
        QTest::keyClicks(e, "def");
        QVERIFY(w.close());
        QCOMPARE(read(d.filePath(scene)), "First abcdef");
        QVERIFY(read(d.filePath(stats)).contains("total_open_ms"));
    }
    void watchAndAutosave() {
        QTemporaryDir d;
        project(d);
        QSettings().setValue("preferences/autosave", 1);
        Window w(d.filePath("missing"));
        QVERIFY(w.openProject(d.path()));
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        auto e = w.findChild<RawEdit *>();
        auto path = d.filePath(scene);
        QTest::keyClicks(e, "New ");
        QTRY_COMPARE_WITH_TIMEOUT(read(path), QByteArray("New First"), 4000);
        QVERIFY(!w.windowTitle().endsWith('*'));
        put(d.filePath("incoming"), "Other");
        QVERIFY(::rename(QFile::encodeName(d.filePath("incoming")), QFile::encodeName(path)) == 0);
        QTRY_COMPARE_WITH_TIMEOUT(e->toPlainText(), QString("Other"), 3000);
        e->history(false);
        QCOMPARE(e->toPlainText(), "Other");
        put(path, "Again");
        QTRY_COMPARE_WITH_TIMEOUT(e->toPlainText(), QString("Again"), 3000);
        put(d.filePath("other-files/new.md"), "note");
        auto model = w.findChild<QTreeView *>()->model();
        auto exists = [&] {
            return !model
                        ->match(model->index(0, 0), Browser::Path, QString("other-files/new.md"), 1,
                                Qt::MatchExactly | Qt::MatchRecursive)
                        .isEmpty();
        };
        QTRY_VERIFY_WITH_TIMEOUT(exists(), 3000);
        QVERIFY(
            QFile::rename(d.filePath("other-files/new.md"), d.filePath("other-files/renamed.md")));
        QTRY_VERIFY_WITH_TIMEOUT(!exists(), 3000);
        QVERIFY(w.close());
    }
    void closeFailure() {
        QTemporaryDir d;
        project(d);
        Window w(d.filePath("missing"));
        QVERIFY(w.openProject(d.path()));
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        auto e = w.findChild<RawEdit *>();
        QTest::keyClicks(e, "mine ");
        auto path = d.filePath(scene);
        QVERIFY(QFile::remove(path));
        QVERIFY(QFile::link(d.filePath(other), path));
        QTimer::singleShot(40, &w, [] { clickButton("Cancel"); });
        QVERIFY(!w.close());
        QVERIFY(w.windowTitle().endsWith('*'));
        QCOMPARE(e->toPlainText(), "mine First");
        QTimer::singleShot(40, &w, [] { clickButton("Close anyway"); });
        QVERIFY(w.close());
        QCOMPARE(read(d.filePath(other)), "Second");
    }
    void exactSource() {
        QTemporaryDir d;
        QByteArray original = "\xef\xbb\xbf"
                              "é🙂 \r\n\n[one]x[/one]\r\nA\xe2\x80\xa9"
                              "B\n";
        put(d.filePath(scene), original);
        ProjectFiles files(d.path());
        Documents docs(files);
        auto &b = docs.load(scene, files.read(scene, 1000), true);
        RawEdit e;
        e.bind(&docs, scene, false);
        QVERIFY(e.mode(false));
        auto check = [&] {
            return e.document()->toRawText().replace(QChar::ParagraphSeparator, '\n') ==
                   b.display();
        };
        QVERIFY(check());
        e.justify(true);
        QVERIFY(!b.dirty());
        for (int i = 0; i < 60; ++i) {
            auto cursor = e.textCursor();
            cursor.movePosition(QTextCursor::Start);
            for (int j = 0; j < i % 15; ++j)
                cursor.movePosition(QTextCursor::NextCharacter);
            if (i % 3 == 0)
                cursor.movePosition(QTextCursor::NextCharacter, QTextCursor::KeepAnchor, 2);
            e.setTextCursor(cursor);
            if (i % 5 == 1)
                QTest::keyClick(&e, Qt::Key_Backspace);
            else if (i % 5 == 2)
                QTest::keyClick(&e, Qt::Key_Delete);
            else if (i % 5 == 3)
                QTest::keyClick(&e, Qt::Key_Return);
            else
                e.insertPlainText("λ");
            QVERIFY2(check(), qPrintable(QString("operation %1").arg(i)));
        }
        while (!b.undo.isEmpty()) {
            e.history(false);
            QVERIFY(check());
        }
        QCOMPARE(b.bytes, original);
        QVERIFY(!b.dirty());
        QVERIFY(docs.sync(true, cancel).saved.isEmpty());
        QCOMPARE(read(d.filePath(scene)), original);
    }
    void dirtyPrompt() {
        QTemporaryDir d;
        project(d);
        Window w(d.filePath("missing"));
        QVERIFY(w.openProject(d.path()));
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        auto e = w.findChild<RawEdit *>();
        auto path = d.filePath(scene);
        QTest::keyClicks(e, "Mine ");
        put(path, "Theirs");
        QTimer answer;
        connect(&answer, &QTimer::timeout, &w, [&] {
            if (QApplication::activeModalWidget()) {
                answer.stop();
                clickButton("Cancel");
            }
        });
        answer.start(50);
        QTRY_VERIFY_WITH_TIMEOUT(!answer.isActive(), 4000);
        QCOMPARE(read(path), "Theirs");
        QCOMPARE(e->toPlainText(), "Mine First");
        QVERIFY(w.windowTitle().endsWith('*'));
        QTimer::singleShot(50, &w, [] { clickButton("Reload from disk"); });
        QTest::keyClick(e, Qt::Key_S, Qt::ControlModifier);
        QCOMPARE(e->toPlainText(), "Theirs");
        QVERIFY(!w.windowTitle().endsWith('*'));
        QVERIFY(w.close());
    }
    void navigation() {
        QTemporaryDir d;
        auto bytes = QByteArray("one two three ").repeated(40) + "\nend";
        put(d.filePath(scene), bytes);
        ProjectFiles files(d.path());
        Documents docs(files);
        auto &b = docs.load(scene, files.read(scene, 1024), true);
        RawEdit e;
        e.resize(180, 140);
        e.bind(&docs, scene, false);
        QVERIFY(e.mode(false));
        e.show();
        QVERIFY(QTest::qWaitForWindowExposed(&e));
        QTest::keyClick(&e, Qt::Key_End);
        auto pos = e.textCursor().position();
        QVERIFY(pos > 0 && pos < 560);
        QTest::keyClick(&e, Qt::Key_Down);
        QVERIFY(e.textCursor().position() > pos);
        QTest::keyClick(&e, Qt::Key_Home);
        QVERIFY(e.textCursor().position() > 0);
        QTest::keyClick(&e, Qt::Key_Down, Qt::ControlModifier);
        QCOMPARE(e.textCursor().blockNumber(), 1);
        QTest::keyClick(&e, Qt::Key_Up, Qt::ControlModifier | Qt::ShiftModifier);
        QVERIFY(e.textCursor().hasSelection());
        QCOMPARE(e.textCursor().blockNumber(), 0);
        e.resize(400, 200);
        QCOMPARE(b.bytes, bytes);
        e.goTo(1);
        QTest::keyClick(&e, Qt::Key_Delete, Qt::ControlModifier);
        QVERIFY(b.bytes.startsWith("two"));
        e.history(false);
        QCOMPARE(b.bytes, bytes);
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
    EditingTest suite;
    return QTest::qExec(&suite, argc, argv);
}
#include "editing.moc"
