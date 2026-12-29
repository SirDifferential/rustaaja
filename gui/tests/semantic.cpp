#include "app/browser.h"
#include "spelling/live.h"
#include <QAccessible>
#include <QClipboard>
#include <QContextMenuEvent>
#include <QDialogButtonBox>
#include <QInputMethodEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QPushButton>
#include <QScrollBar>
#include <QTabWidget>
#include <QTextBlock>
#include <QToolBar>
#include <QToolButton>
#include <QtTest>
#include <sys/resource.h>
using namespace rustaaja;
namespace {
const QString scene = "manuscript/p/c/one.txt", other = "manuscript/p/c/two.txt";
const QByteArray tags = "[tags.voice]\nkind='inline'\n[tags.emphasis]\nkind='inline'\n[tags.verse]"
                        "\nkind='block'\nwhitespace='preserve-lines'\n[tags.quote]\nkind='block'\n";
const char *mime = "application/x-rustaaja-semantic+json";
void put(QString path, QByteArray bytes) {
    QVERIFY(QDir().mkpath(QFileInfo(path).path()));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    QCOMPARE(file.write(bytes), bytes.size());
}
struct Editor : RawEdit {
    using RawEdit::createMimeDataFromSelection;
    void range(int a, int b) {
        QTextCursor c(document());
        c.setPosition(a);
        c.setPosition(b, QTextCursor::KeepAnchor);
        setTextCursor(c);
    }
};
auto cancel = [](auto &, auto &) { return Decision::Cancel; };
long peakKiB() {
    struct rusage usage {};
    return getrusage(RUSAGE_SELF, &usage) == 0 ? usage.ru_maxrss : -1;
}
struct Fixture {
    QTemporaryDir d;
    ProjectFiles files{d.path()};
    Documents docs{files};
    Editor e;
    Buffer *b;
    Fixture(QByteArray text) {
        put(d.filePath("markup.toml"), tags);
        put(d.filePath(scene), text);
        docs.refreshRegistry();
        b = &docs.load(scene, files.read(scene, 8388608), true);
        e.bind(&docs, scene, false);
    }
};
} // namespace
class SemanticTest : public QObject {
    Q_OBJECT
  private slots:
    void spellingActions() {
        Fixture f("zzqxx qxxzz ZZQXX’s");
        ProjectDictionary project(f.files);
        auto &e = f.e;
        e.setSpellingProject(&project);
        e.show();
        QTRY_COMPARE(e.extraSelections().size(), 3);
        e.range(0, 5);
        auto invoke = [&](int pos, int action, QString word, QString name) {
            QTextCursor cursor(e.document());
            cursor.setPosition(pos);
            const auto point = e.cursorRect(cursor).center();
            QTimer::singleShot(0, &e, [&] {
                auto popup = qobject_cast<QMenu *>(QApplication::activePopupWidget());
                QVERIFY(popup);
                const auto actions = popup->actions();
                popup->close();
                QCOMPARE(actions[0]->text(), "Ignore word");
                QCOMPARE(actions[1]->text(), "Learn word " + word);
                QCOMPARE(actions[2]->text(), "Learn name " + name);
                QVERIFY(actions[3]->isSeparator());
                QCOMPARE(actions[4]->text(), "Undo");
                actions[action]->trigger();
            });
            QContextMenuEvent event(QContextMenuEvent::Mouse, point,
                                    e.viewport()->mapToGlobal(point));
            QApplication::sendEvent(e.viewport(), &event);
        };
        invoke(8, 1, "qxxzz", "qxxzz");
        QTRY_COMPARE(e.extraSelections().size(), 2);
        QVERIFY(project.accepts("qxxzz"));
        QVERIFY(!project.accepts("qxxzz's"));
        QCOMPARE(e.textCursor().selectedText(), "zzqxx");
        invoke(2, 0, "zzqxx", "zzqxx");
        QVERIFY(project.accepts("ZZQXX’s"));
        QTest::qWait(250);
        QVERIFY(e.extraSelections().isEmpty());
        QVERIFY(!f.b->dirty());
        ProjectDictionary reopened(f.files);
        e.setSpellingProject(&reopened);
        QTRY_COMPARE(e.extraSelections().size(), 2);
        QCOMPARE(e.extraSelections().first().cursor.selectedText(), "zzqxx");
        invoke(14, 2, "ZZQXX’s", "ZZQXX");
        QTRY_VERIFY(e.extraSelections().isEmpty());
        QVERIFY(reopened.accepts("zzqxx"));
        QVERIFY(reopened.accepts("ZZQXX's"));
        QVERIFY(!f.b->dirty());
        QVERIFY(f.b->undo.isEmpty());
        auto draft = reopened.options();
        draft.words.clear();
        QVERIFY(reopened.save(draft).isEmpty());
        QTRY_COMPARE(e.extraSelections().size(), 3);
    }

    void spellingOptions() {
        Fixture f("zzqx");
        ProjectDictionary project(f.files);
        Settings settings;
        project.ignore("zzqx");
        QVERIFY(project.learn("Zzqw").isEmpty());
        QVERIFY(project.learn("Wqqz").isEmpty());
        for (const bool accept : {false, true}) {
            QTimer::singleShot(0, &f.e, [accept] {
                auto dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
                QVERIFY(dialog);
                auto tabs = dialog->findChild<QTabWidget *>();
                tabs->setCurrentIndex(2);
                QVERIFY(tabs->tabText(2).contains("Proofreading"));
                auto list = dialog->findChild<QListWidget *>("learnedWords");
                auto buttons = dialog->findChild<QDialogButtonBox *>();
                auto click = [&](const QString &text) {
                    for (auto button : dialog->findChildren<QPushButton *>())
                        if (button->text() == text) {
                            button->click();
                            return;
                        }
                    QFAIL("Missing button");
                };
                QCOMPARE(list->count(), 2);
                dialog->findChild<QLineEdit *>("wordSearch")->setText("ZQ");
                QCOMPARE(list->count(), 1);
                list->item(0)->setSelected(true);
                click("Remove selected");
                dialog->findChild<QLineEdit *>("newWord")->setText("Xqzz");
                click("Learn word");
                QCOMPARE(list->count(), 2);
                dialog->findChild<QLineEdit *>("newWord")->setText("Xqzz’s");
                click("Learn name");
                QCOMPARE(list->count(), 3);
                click("Clear temporary ignores");
                buttons->button(accept ? QDialogButtonBox::Ok : QDialogButtonBox::Cancel)->click();
            });
            QCOMPARE(options(&f.e, settings, &project), accept);
            QCOMPARE(project.accepts("zzqx"), !accept);
            QCOMPARE(project.accepts("Zzqw"), !accept);
            QCOMPARE(project.accepts("Xqzz"), accept);
            QCOMPARE(project.accepts("Xqzz’s"), accept);
            QVERIFY(project.accepts("Wqqz"));
        }
    }

    void spellingSwitchDictionary() {
        Fixture f("zzqxx word");
        ProjectDictionary project(f.files);
        f.e.setSpellingProject(&project);
        f.e.show();
        QTRY_COMPARE(f.e.extraSelections().size(), 1);
        QCOMPARE(f.e.extraSelections().first().cursor.selectedText(), "zzqxx");
        auto next = project.options();
        next.id = "tiny";
        next.custom = f.d.filePath("tiny.aff");
        put(next.custom, "SET UTF-8\n");
        put(f.d.filePath("tiny.dic"), "1\nzzqxx\n");
        QCOMPARE(project.save(next), QString());
        QTRY_COMPARE(f.e.extraSelections().size(), 1);
        QCOMPARE(f.e.extraSelections().first().cursor.selectedText(), "word");
        QVERIFY(QFile::remove(next.custom));
        project.refresh();
        QTRY_VERIFY(!project.lookupError.isEmpty());
        QVERIFY(f.e.extraSelections().isEmpty());
    }

    void spellingThemes() {
        Fixture f("[voice]zzqxx[/voice] zzqxx");
        Preview preview;
        auto editor = preview.source;
        preview.resize(780, 500);
        preview.show();
        preview.showFile(f.files, scene, f.files.scan().entries.value(scene), &f.docs, true, false);
        for (auto scheme : {Scheme::Green, Scheme::Amber, Scheme::Light, Scheme::Dark}) {
            Settings settings;
            settings.scheme = scheme;
            preview.apply(settings);
            QTRY_COMPARE(editor->extraSelections().size(), 2);
            // Verify that Qt actually paints the red waves over styled and plain text.
            const auto image = editor->viewport()->grab().toImage();
            const auto scale = image.devicePixelRatio();
            for (const auto &mark : editor->extraSelections()) {
                auto from = mark.cursor, to = mark.cursor;
                from.setPosition(mark.cursor.selectionStart());
                to.setPosition(mark.cursor.selectionEnd());
                const auto bounds = editor->cursorRect(from).united(editor->cursorRect(to));
                int red = 0;
                for (int y = bounds.center().y() * scale; y < (bounds.bottom() + 3) * scale; ++y)
                    for (int x = bounds.left() * scale; x < bounds.right() * scale; ++x) {
                        auto ink = image.pixelColor(x, y);
                        if (ink.red() > ink.green() + 80 && ink.red() > ink.blue() + 80)
                            ++red;
                    }
                QVERIFY2(red > 4, "Missing visible spelling underline");
            }
        }
        QVERIFY(!f.b->dirty());
    }

    void rapidDictionaryChanges() {
        Fixture f("zzqxx zzqyy");
        ProjectDictionary project(f.files);
        f.e.setSpellingProject(&project);
        f.e.show();
        for (const auto &id : {QString("first"), QString("last")}) {
            put(f.d.filePath(id + ".aff"), "SET UTF-8\n");
            put(f.d.filePath(id + ".dic"), id == "first" ? "1\nzzqxx\n" : "1\nzzqyy\n");
        }
        for (int i = 0; i < 12; ++i) {
            auto next = project.options();
            next.id = i % 2 ? "last" : "first";
            next.custom = f.d.filePath(next.id + ".aff");
            QCOMPARE(project.save(next), QString());
            QTest::qWait(10);
        }
        QTRY_COMPARE(f.e.extraSelections().size(), 1);
        QCOMPARE(f.e.extraSelections().first().cursor.selectedText(), "zzqxx");
        put(f.d.filePath("last.dic"), "invalid\n");
        project.refresh();
        QTRY_VERIFY(!project.lookupError.isEmpty());
        QVERIFY(f.e.extraSelections().isEmpty());
        f.e.range(0, 0);
        QTest::keyClicks(&f.e, "x");
        QCOMPARE(f.b->bytes, "xzzqxx zzqyy");
        put(f.d.filePath("last.dic"), "1\nxzzqxx\n");
        project.refresh();
        QTRY_COMPARE(f.e.extraSelections().size(), 1);
        QCOMPARE(f.e.extraSelections().first().cursor.selectedText(), "zzqyy");
        QVERIFY(project.lookupError.isEmpty());
    }

    void liveSpelling() {
        const QByteArray text =
            "😀 can’t don't dog's books’ 123 3rd well-known "
            "diction[voice][emphasis]narr[/emphasis][/voice]y "
            "zzq\xcc\x81x-hello\n\n"
            "[image src=\"assets/images/x.png\" alt=\"zzqxx\" width=\"42.5%\" /]";
        Fixture f(text);
        auto &e = f.e;
        QVERIFY(e.isFormatted());
        e.resize(230, 540);
        e.show();
        const int count = f.b->count();
        const auto revision = f.b->revision;
        e.range(0, 2);
        QTest::keyClick(&e, Qt::Key_Plus, Qt::ControlModifier);
        QTRY_COMPARE(e.extraSelections().size(), 2);
        auto marks = e.extraSelections();
        QCOMPARE(marks.first().cursor.selectedText(), "dictionnarry");
        QCOMPARE(marks.last().cursor.selectedText(), QString("zzq\xcc\x81x"));
        QCOMPARE(marks.first().format.underlineStyle(), QTextCharFormat::WaveUnderline);
        QCOMPARE(marks.first().format.underlineColor(), QColor("#ef4444"));
        QCOMPARE(e.textCursor().selectedText(), QString("😀"));
        auto nested = marks.first().cursor;
        nested.setPosition(nested.selectionStart() + 8);
        QCOMPARE(nested.charFormat().underlineStyle(), QTextCharFormat::SingleUnderline);
        QVERIFY(nested.charFormat().background().style() != Qt::NoBrush);
        QCOMPARE(f.b->bytes, text);
        QCOMPARE(f.b->revision, revision);
        QCOMPARE(f.b->count(), count);
        QVERIFY(!f.b->dirty());
        QVERIFY(f.b->undo.isEmpty());
        QVERIFY(e.mode(false));
        QVERIFY(e.extraSelections().isEmpty());
        QTest::qWait(220);
        QVERIFY(e.extraSelections().isEmpty());
        QVERIFY(e.mode(true));
        QTRY_COMPARE(e.extraSelections().size(), 2);
        e.bind(nullptr, {}, true);
        QVERIFY(e.extraSelections().isEmpty());
    }

    void spellingFileScope() {
        Fixture f("zzqxx");
        auto &e = f.e;
        e.show();
        QTRY_COMPARE(e.extraSelections().size(), 1);
        for (const QString &name : {QString("other.txt"), QString("other.md")}) {
            put(f.d.filePath(name), "zzqxx");
            const bool manuscript = name.endsWith(".md");
            f.docs.load(name, f.files.read(name, 8388608), manuscript);
            e.bind(&f.docs, name, false);
            QCOMPARE(e.isFormatted(), manuscript);
            QVERIFY(e.extraSelections().isEmpty());
            QTest::qWait(250);
            QVERIFY(e.extraSelections().isEmpty());
        }
    }

    void spellingWhileEditing() {
        Fixture f("");
        auto &e = f.e;
        e.show();
        QTest::keyClicks(&e, "zzqxx");
        QTest::qWait(300);
        QVERIFY(e.extraSelections().isEmpty());
        e.range(0, 0);
        QTRY_COMPARE(e.extraSelections().size(), 1);
        e.range(2, 2);
        QInputMethodEvent preedit("a", {});
        QApplication::sendEvent(&e, &preedit);
        QTest::qWait(220);
        QVERIFY(e.extraSelections().isEmpty());
        QInputMethodEvent cancel;
        QApplication::sendEvent(&e, &cancel);
        QTRY_COMPARE(e.extraSelections().size(), 1);
        e.range(5, 5);
        QTest::keyClicks(&e, "x");
        QVERIFY(e.extraSelections().isEmpty());
        QTest::keyClicks(&e, " ");
        QTRY_COMPARE(e.extraSelections().size(), 1);
        QMimeData data;
        data.setText("zzqxx");
        QVERIFY(e.pasteData(data));
        QTRY_COMPARE(e.extraSelections().size(), 2);
        e.history(false);
        QTRY_COMPARE(e.extraSelections().size(), 1);
        e.history(true);
        QTRY_COMPARE(e.extraSelections().size(), 2);
        QCOMPARE(f.b->bytes, "zzqxxx zzqxx");
        e.selectAll();
        QVERIFY(e.toggle("voice"));
        QTRY_COMPARE(e.extraSelections().size(), 2);
        QCOMPARE(f.b->bytes, "[voice]zzqxxx zzqxx[/voice]");
    }

    void spellingNavigation() {
        Fixture f("zzqxx\n" + QByteArray("word\n").repeated(120) +
                  "😀 [voice]zzq[/voice]qyy word qxxzz");
        ProjectDictionary project(f.files);
        Preview preview;
        auto e = preview.source;
        e->setSpellingProject(&project);
        preview.resize(780, 300);
        preview.showFile(f.files, scene, f.files.scan().entries.value(scene), &f.docs, true, false);
        preview.show();
        auto prev = preview.findChild<QToolButton *>("previousSpelling");
        auto next = preview.findChild<QToolButton *>("nextSpelling");
        QVERIFY(prev && prev->isVisible() && next && next->isVisible());
        QTRY_COMPARE(e->extraSelections().size(), 1);
        auto jump = [&](QToolButton *button, QString word) {
            QTest::mouseClick(button, Qt::LeftButton);
            QTRY_COMPARE(e->textCursor().selectedText(), word);
            QVERIFY(e->viewport()->rect().intersects(e->cursorRect()));
            QCOMPARE(preview.focusWidget(), e);
        };
        jump(next, "zzqxx");
        jump(next, "zzqqyy");
        jump(prev, "zzqxx");
        jump(prev, "qxxzz");
        jump(next, "zzqxx");
        e->goTo(60);
        jump(next, "zzqqyy");
        e->goTo(60);
        jump(prev, "zzqxx");
        project.ignore("zzqqyy");
        jump(next, "qxxzz");
        QVERIFY(project.learn("qxxzz").isEmpty());
        jump(prev, "zzqxx");
        project.ignore("zzqxx");
        e->goTo(60);
        const auto position = e->textCursor().position();
        const auto scroll = e->verticalScrollBar()->value();
        next->click();
        prev->click();
        QTest::qWait(250);
        QCOMPARE(e->textCursor().position(), position);
        QVERIFY(!e->textCursor().hasSelection());
        QCOMPARE(e->verticalScrollBar()->value(), scroll);
        QVERIFY(!f.b->dirty());
        QVERIFY(f.b->undo.isEmpty());
        QVERIFY(e->mode(false));
        QVERIFY(!prev->isVisible() && !next->isVisible());
    }

    void spellingNavigationAfterEdit() {
        Fixture f("word zzqxx");
        auto &e = f.e;
        e.show();
        e.stepSpelling(true);
        QTRY_COMPARE(e.textCursor().selectedText(), "zzqxx");
        e.range(0, 0);
        QTest::keyClicks(&e, "word ");
        e.stepSpelling(true);
        QTRY_COMPARE(e.textCursor().selectionStart(), 10);
        QCOMPARE(e.textCursor().selectedText(), "zzqxx");
        QVERIFY(e.replace("word"));
        e.range(1, 3);
        e.stepSpelling(false);
        QTest::qWait(250);
        QCOMPARE(e.textCursor().selectedText(), "or");
    }

    void spellingScroll() {
        Fixture f("zzqxx\n" + QByteArray("word\n").repeated(120) + "zzqqyy");
        auto &e = f.e;
        e.resize(350, 240);
        e.show();
        QTRY_COMPARE(e.extraSelections().size(), 1);
        QCOMPARE(e.extraSelections().first().cursor.selectedText(), "zzqxx");
        e.verticalScrollBar()->setValue(e.verticalScrollBar()->maximum());
        QTRY_VERIFY(!e.extraSelections().isEmpty() &&
                    e.extraSelections().first().cursor.selectedText() == "zzqqyy");
    }

    void spellingWithoutWrapping() {
        Fixture f("zzqxx " + QByteArray("word ").repeated(800) + "zzqqyy");
        auto &e = f.e;
        e.setLineWrapMode(QTextEdit::NoWrap);
        e.resize(350, 240);
        e.show();
        QTRY_COMPARE(e.extraSelections().size(), 1);
        QCOMPARE(e.extraSelections().first().cursor.selectedText(), "zzqxx");
        e.horizontalScrollBar()->setValue(e.horizontalScrollBar()->maximum());
        QTRY_VERIFY(!e.extraSelections().isEmpty() &&
                    e.extraSelections().first().cursor.selectedText() == "zzqqyy");
    }

    void spellingStaleReply() {
        // Hold the worker pool until the editor has switched documents.
        auto pool = &LiveSpelling::pool();
        const int maximum = pool->maxThreadCount();
        pool->setMaxThreadCount(1);
        QSemaphore started, release;
        pool->start([&] {
            started.release();
            release.tryAcquire(1, 3000);
        });
        started.acquire();
        Fixture f("zzqxx");
        auto &e = f.e;
        e.show();
        e.stepSpelling(true);
        QTest::qWait(250);
        QTest::keyClicks(&e, "a");
        put(f.d.filePath(other), "correct zzqqyy");
        f.docs.load(other, f.files.read(other, 8388608), true);
        e.bind(&f.docs, other, false);
        QTest::qWait(200);
        release.release();
        pool->setMaxThreadCount(maximum);
        QCOMPARE(f.b->bytes, "azzqxx");
        QTRY_COMPARE(e.extraSelections().size(), 1);
        QCOMPARE(e.extraSelections().first().cursor.selectedText(), "zzqqyy");
        QVERIFY(!e.textCursor().hasSelection());
        QCOMPARE(e.textCursor().position(), 0);
    }

    void scrollableDocumentMargins() {
        const auto text = QByteArray("Text\n\n").repeated(60) + "End";
        Fixture f(text);
        auto &e = f.e;
        e.resize(500, 400);
        e.show();
        QVERIFY(QTest::qWaitForWindowExposed(&e));
        for (bool formatted : {true, false, true}) {
            QVERIFY(e.mode(formatted));
            auto top = e.cursorRect().top();
            QCOMPARE(top, qRound(e.document()->documentMargin()) + 72);
            e.verticalScrollBar()->setValue(100);
            QCOMPARE(e.cursorRect().top(), top - 100);
            e.verticalScrollBar()->setValue(0);
            QCOMPARE(e.textCursor().position(), 0);

            e.verticalScrollBar()->setValue(e.verticalScrollBar()->maximum());
            QCOMPARE(e.textCursor().position(), 0);
            QTextCursor end(e.document());
            end.movePosition(QTextCursor::End);
            QVERIFY(e.viewport()->height() - e.cursorRect(end).bottom() >= 160);
            QTest::mouseClick(e.viewport(), Qt::LeftButton, Qt::NoModifier,
                              QPoint(100, e.viewport()->height() - 10));
            QCOMPARE(e.textCursor().position(), end.position());
            QVERIFY(!e.textCursor().movePosition(QTextCursor::NextCharacter));
            e.moveCursor(QTextCursor::Start);
            e.verticalScrollBar()->setValue(0);
            QCOMPARE(f.b->bytes, text);
            QVERIFY(!f.b->dirty());
        }
    }
    void formatBar() {
        QTemporaryDir d;
        QProcess init;
        init.start(REAL_CLI, {"init", d.path()});
        QVERIFY(init.waitForFinished());
        QCOMPARE(init.exitCode(), 0);
        put(d.filePath(scene), "Text");
        ProjectFiles files(d.path());
        Documents docs(files);
        Preview preview;
        preview.resize(950, 400);
        preview.show();
        auto bar = preview.findChild<QToolBar *>("formatBar");
        auto editor = preview.source;
        QVERIFY(bar);
        auto show = [&](bool locked) {
            docs.refreshRegistry();
            preview.showFile(files, scene, files.scan().entries.value(scene), &docs, true, locked);
        };
        show(false);
        QVERIFY(QTest::qWaitForWindowExposed(&preview));
        QVERIFY(bar->isVisible());
        auto actions = bar->actions();
        auto style = qobject_cast<QPushButton *>(bar->widgetForAction(actions.takeFirst()));
        QVERIFY(style && style->menu());
        auto image = actions.takeLast();
        QCOMPARE(image->text(), "Insert image…");
        QVERIFY(bar->widgetForAction(image)->isVisible());
        QCOMPARE(actions.size(), 11);
        for (auto action : actions) {
            auto button = bar->widgetForAction(action);
            QVERIFY2(button->isVisible(), qPrintable(action->text()));
            QVERIFY(button->x() > style->x());
            editor->selectAll();
            QTest::mouseClick(button, Qt::LeftButton);
            auto tag = action->text().toUtf8();
            QVERIFY2(docs.find(scene)->bytes.startsWith("[" + tag + "]"), tag.constData());
            QCOMPARE(preview.focusWidget(), editor);
            editor->history(false);
            QCOMPARE(docs.find(scene)->bytes, "Text");
        }
        QAction print("Approximate print preview…", &preview);
        preview.addPrintPreview(&print);
        preview.resize(600, 400);
        auto printButton = preview.findChild<QToolButton *>("previewButton");
        auto next = preview.findChild<QToolButton *>("nextSpelling");
        auto mode = preview.findChild<QPushButton *>("editorMode");
        QVERIFY(printButton && next && mode);
        QTRY_VERIFY(printButton->isVisible());
        QCOMPARE(preview.width(), 600);
        QVERIFY(next->isVisible() && mode->isVisible());
        QVERIFY(printButton->mapTo(&preview, QPoint()).x() < next->mapTo(&preview, QPoint()).x());
        QVERIFY(mode->geometry().right() >= preview.width() - 15);
        QVERIFY(editor->mode(false));
        QVERIFY(!bar->isVisible());
        QVERIFY(!printButton->isVisible() && !next->isVisible() && mode->isVisible());
        QVERIFY(editor->mode(true));
        show(true);
        QVERIFY(!bar->isVisible());
        put(d.filePath("markup.toml"), tags);
        show(false);
        QVERIFY(bar->isVisible());
        QStringList visible;
        for (auto action : actions)
            if (action->isVisible())
                visible << action->text();
        QCOMPARE(visible, QStringList({"emphasis", "verse"}));
        style->menu()->aboutToShow();
        QVERIFY(style->menu()->actions().contains(image));
        for (auto action : style->menu()->actions())
            if (action->text() == "voice") {
                editor->selectAll();
                action->trigger();
            }
        QCOMPARE(docs.find(scene)->bytes, "[voice]Text[/voice]");
    }
    void modeAcrossDocuments() {
        Fixture f("[voice]One[/voice]");
        put(f.d.filePath(other), "[voice]Two[/voice]");
        put(f.d.filePath("broken.txt"), "[voice]Unclosed");
        Preview preview;
        auto editor = preview.source;
        auto mode = preview.findChild<QPushButton *>("editorMode");
        QVERIFY(mode);
        auto open = [&](QString path, bool prose = true) {
            preview.showFile(f.files, path, f.files.scan().entries.value(path), &f.docs, prose,
                             false);
        };
        open(scene);
        QVERIFY(editor->isFormatted());
        mode->click();
        open("markup.toml", false);
        open(other);
        QVERIFY(!editor->isFormatted());
        QCOMPARE(editor->toPlainText(), "[voice]Two[/voice]");
        mode->click();
        open(scene);
        QVERIFY(editor->isFormatted());
        QCOMPARE(editor->toPlainText(), "One");
        open("broken.txt");
        QVERIFY(!editor->isFormatted());
        open(other);
        QVERIFY(editor->isFormatted());
        QVERIFY(editor->revealMode(false));
        open(scene);
        QVERIFY(editor->isFormatted());
        QCOMPARE(f.docs.find(scene)->bytes, "[voice]One[/voice]");
        QCOMPARE(f.docs.find(other)->bytes, "[voice]Two[/voice]");
    }
    void composition() {
        Fixture f("A");
        auto &e = f.e;
        e.show();
        QVERIFY(QTest::qWaitForWindowExposed(&e));
        auto iface = QAccessible::queryAccessibleInterface(&e);
        QVERIFY(iface && iface->textInterface());
        e.moveCursor(QTextCursor::End);
        QKeyEvent dead(QEvent::KeyPress, Qt::Key_Dead_Acute, Qt::NoModifier);
        QApplication::sendEvent(&e, &dead);
        QInputMethodEvent pre("kana", {});
        QApplication::sendEvent(&e, &pre);
        QVERIFY(!f.b->dirty());
        QInputMethodEvent commit;
        commit.setCommitString("仮名[🌊]");
        QApplication::sendEvent(&e, &commit);
        QCoreApplication::processEvents();
        QCOMPARE(f.b->bytes, "A仮名\\[🌊\\]");
        QCOMPARE(e.toPlainText(), e.view().text);
        e.history(false);
        QVERIFY(!f.b->dirty());
        QInputMethodEvent replacement;
        replacement.setCommitString("語", -1, 1);
        e.moveCursor(QTextCursor::End);
        QApplication::sendEvent(&e, &replacement);
        QCOMPARE(f.b->bytes, "語");
    }
    void imagePaste() {
        Fixture f("[image src=\"assets/images/x.png\" alt=\"hidden\" width=\"42.5%\" /]");
        f.e.selectAll();
        QScopedPointer<QMimeData> data(f.e.createMimeDataFromSelection());
        Fixture target("");
        QVERIFY(!target.e.pasteData(*data));
        auto file = target.d.filePath("assets/images/x.png");
        put(file, "invalid");
        QVERIFY(!target.e.pasteData(*data));
        QImage img(8, 8, QImage::Format_RGB32);
        img.fill(Qt::blue);
        QVERIFY(img.save(file));
        QVERIFY(target.e.pasteData(*data));
        QCOMPARE(target.b->bytes, f.b->bytes);
        QCOMPARE(target.b->count(), 0);
        target.e.history(false);
        QVERIFY(!target.b->dirty());
    }
    void crossBlock() {
        Fixture f("[quote]\nFirst\n[/quote]\n\nSecond");
        auto &e = f.e;
        e.range(1, 10);
        QScopedPointer<QMimeData> data(e.createMimeDataFromSelection());
        QVERIFY(data->hasFormat(mime));
        Fixture target("");
        QVERIFY(target.e.pasteData(*data));
        QCOMPARE(target.e.view().cells[0].blocks, QStringList{"quote"});
        QVERIFY(target.e.view().cells.last().blocks.isEmpty());
        e.selectAll();
        QVERIFY(e.toggle("voice"));
        QCOMPARE(f.b->bytes, "[quote]\n[voice]First[/voice]\n[/quote]\n\n[voice]Second[/voice]");
        e.history(false);
        QVERIFY(!f.b->dirty());
        e.range(0, 5);
        QVERIFY(e.replace(""));
        QCOMPARE(f.b->bytes, "\n\nSecond");
    }
    void structuralCount() {
        Fixture f("[voice]One[/voice] two");
        put(f.d.filePath("structure.toml"), "[[parts]]\ndirectory='p'\ntitle='P'\n[[parts.chapters]"
                                            "]\ndirectory='c'\nscenes=['one.txt']");
        put(f.d.filePath("book.toml"),
            "schema_version=1\n[book]\ntitle='T'\nauthor='A'\nlanguage='en'");
        auto apply = [&](Mutation m) {
            auto r = Structure(f.files).apply(m);
            QVERIFY2(r.committed, qPrintable(r.error));
            f.docs.remap(r);
        };
        apply(Mutation(Action::Disable, {scene}));
        QCOMPARE(f.docs.todayWords(), 0);
        f.e.moveCursor(QTextCursor::End);
        QVERIFY(f.e.replace(" three"));
        QVERIFY(f.docs.sync(true, cancel).ok());
        QCOMPARE(f.docs.todayWords(), 1);
        Mutation m(Action::Move, {scene});
        m.confirmed = true;
        m.parent = ProjectFiles::otherRoot;
        apply(m);
        QCOMPARE(f.docs.todayWords(), 1);
        m.paths = {"one.txt"};
        m.parent = "manuscript/p/c";
        apply(m);
        QCOMPARE(f.docs.todayWords(), 1);
        Mutation erase(Action::Remove, {scene});
        erase.confirmed = true;
        apply(erase);
        QCOMPARE(f.docs.todayWords(), -2);
        QCOMPARE(Documents(f.files).todayWords(), 0);
    }
    void transitions() {
        Fixture f("[voice]A🙂[emphasis]é[/emphasis][/voice] B");
        auto &e = f.e;
        auto original = f.b->bytes;
        auto visible = e.view().text;
        int tried = 0;
        for (int a = 0; a <= visible.size(); ++a)
            for (int b = a; b <= visible.size(); ++b) {
                if (!e.view().boundary(a) || !e.view().boundary(b))
                    continue;
                e.range(a, b);
                QVERIFY(e.replace("["));
                QCOMPARE(e.view().text, QString(visible).replace(a, b - a, "["));
                QVERIFY(e.isFormatted());
                e.history(false);
                QCOMPARE(f.b->bytes, original);
                ++tried;
            }
        QVERIFY(tried > 16);
        e.range(0, 0);
        QVERIFY(e.toggle("voice"));
        QTest::keyClicks(&e, "word");
        QVERIFY(f.b->bytes.startsWith("[voice]word[/voice]"));
        e.history(false);
        QCOMPARE(f.b->bytes, original);
        auto revision = f.b->revision;
        QVERIFY(f.docs.edit(scene, 0, 0, "fresh "));
        QVERIFY(!e.replace("stale"));
        QVERIFY(!f.docs.splice(scene, revision, 0, 0, "stale"));
        QCOMPARE(f.b->bytes, "fresh " + original);
    }
    void navigation() {
        Fixture f(QByteArray("one two three ").repeated(40) + "\nend");
        auto &e = f.e;
        e.resize(180, 140);
        e.show();
        QVERIFY(QTest::qWaitForWindowExposed(&e));
        QTest::keyClick(&e, Qt::Key_End);
        auto pos = e.textCursor().position();
        QVERIFY(pos > 0 && pos < 560);
        QTest::keyClick(&e, Qt::Key_Down);
        QVERIFY(e.textCursor().position() > pos);
        QTest::keyClick(&e, Qt::Key_Up);
        QCOMPARE(e.textCursor().position(), pos);
        QTest::keyClick(&e, Qt::Key_Home);
        QCOMPARE(e.textCursor().position(), 0);
        QTest::keyClick(&e, Qt::Key_Down, Qt::ControlModifier);
        QCOMPARE(e.textCursor().blockNumber(), 1);
        QTest::keyClick(&e, Qt::Key_Up, Qt::ControlModifier | Qt::ShiftModifier);
        QVERIFY(e.textCursor().hasSelection());
        e.resize(450, 200);
        QVERIFY(!f.b->dirty());
        e.goTo(1);
        QTest::keyClick(&e, Qt::Key_Right, Qt::ControlModifier | Qt::ShiftModifier);
        QVERIFY(e.textCursor().selectedText().contains("one"));
        e.goTo(1);
        QTest::keyClick(&e, Qt::Key_Delete, Qt::ControlModifier);
        QVERIFY(f.b->bytes.startsWith("two"));
        e.history(false);
        QVERIFY(!f.b->dirty());
        Fixture escaped("\\...é");
        QTest::keyClick(&escaped.e, Qt::Key_Right);
        QCOMPARE(escaped.e.textCursor().position(), 3);
        QTest::keyClick(&escaped.e, Qt::Key_Backspace);
        QCOMPARE(escaped.b->bytes, "é");
    }
    void longScene() {
        auto initial = peakKiB();
        QElapsedTimer timer;
        timer.start();
        auto bytes =
            "[quote]\n" +
            QByteArray("word word word word word word word word word word\n\n").repeated(1500) +
            "end\n[/quote]";
        Fixture f(bytes);
        auto &e = f.e;
        QVERIFY(e.isFormatted());
        e.resize(600, 380);
        e.show();
        QVERIFY(QTest::qWaitForWindowExposed(&e));
        auto ready = timer.elapsed();
        e.range(1, 1);
        QElapsedTimer clock;
        clock.start();
        for (int i = 0; i < 40; ++i) {
            QTest::keyClicks(&e, "x");
            QApplication::processEvents();
        }
        qInfo() << "40 keys in 15k-word styled scene (ms)" << clock.elapsed();
        QCOMPARE(f.b->count(), 15001);
        qInfo() << "15k open ms" << ready << "peak KiB before/after" << initial << peakKiB()
                << "bytes source/visible/cell/capacity" << bytes.size()
                << e.view().text.size() * sizeof(QChar) << sizeof(Cell)
                << e.view().cells.capacity() * sizeof(Cell);
        clock.restart();
        QVERIFY(f.docs.sync(true, cancel).ok());
        qInfo() << "single dirty save microseconds" << clock.nsecsElapsed() / 1000;
        Projection fresh;
        QVERIFY(fresh.parse(f.b->bytes, f.docs.registry));
        QCOMPARE(e.view().text, fresh.text);
        QCOMPARE(e.view().spans.first().stop, fresh.spans.first().stop);
        QCOMPARE(e.view().cells[3].blocks, QStringList{"quote"});
        e.history(false);
        QCOMPARE(f.b->bytes, bytes);
    }
    void registryAndHistory() {
        Fixture f("[voice]one[/voice]");
        auto &e = f.e;
        put(f.d.filePath(other), "other");
        f.docs.load(other, f.files.read(other, 100), true);
        e.moveCursor(QTextCursor::End);
        QVERIFY(e.replace(" two"));
        e.remember();
        e.bind(&f.docs, other, false);
        QVERIFY(e.replace("more "));
        QCOMPARE(f.docs.todayWords(), 2);
        e.bind(&f.docs, scene, false);
        e.history(false);
        QVERIFY(!f.b->dirty());
        QCOMPARE(f.docs.todayWords(), 1);
        put(f.d.filePath("markup.toml"), "[tags]");
        f.docs.refreshRegistry();
        e.bind(&f.docs, scene, false);
        QVERIFY(!e.isFormatted());
        QCOMPARE(e.toPlainText(), "[voice]one[/voice]");
        f.docs.load("other-files/n", Source{"[voice]one[/voice]", {}}, false);
        e.bind(&f.docs, "other-files/n", false);
        QVERIFY(!e.isFormatted());
        QVERIFY(!e.mode(true));
        QCOMPARE(e.toPlainText(), "[voice]one[/voice]");
    }
    void unicodeCli() {
        QTemporaryDir d;
        QProcess cli;
        auto root = d.filePath("sample");
        cli.start(REAL_CLI, {"init", root});
        QVERIFY(cli.waitForFinished());
        QCOMPARE(cli.exitCode(), 0);
        ProjectFiles files(root);
        auto first = Catalog(files).firstScene;
        QByteArray bytes = "can't l’été café élan αβγ 12.34 ███ ... 👋 一二三 ⛄ "
                           "\n\n[emphasis]te[/emphasis]st \\[literal\\]";
        put(root + "/" + first, bytes);
        cli.setWorkingDirectory(root);
        cli.start(REAL_CLI, {"stats", "--by-scene", "--format", "ndjson"});
        QVERIFY(cli.waitForFinished());
        QCOMPARE(cli.exitCode(), 0);
        for (auto line : cli.readAllStandardOutput().split('\n')) {
            auto row = QJsonDocument::fromJson(line).object();
            if (row["event"] != "stats_row" || row["kind"] != "scene")
                continue;
            QCOMPARE(proseWords(bytes, Documents(files).registry), row["words"].toInt());
            return;
        }
        QFAIL("No scene statistics");
    }
    void visualParagraphIndents() {
        QWidget window;
        const QByteArray original = QByteArray("word ").repeated(40) +
                                    "\n“Text”\n\n[verse]\n[voice]One[/voice]\nTwo\n[/verse]\n"
                                    "[voice]First[/voice]\nLast";
        Fixture f(original);
        auto &e = f.e;
        e.setParent(&window);
        e.resize(280, 550);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        auto first = e.document()->begin();
        const auto tab = e.tabStopDistance();
        QVERIFY(first.layout()->lineCount() > 1);
        QCOMPARE(first.layout()->lineAt(0).x() - first.layout()->lineAt(1).x(), tab);
        auto indent = [&](int n) {
            return e.document()->findBlockByNumber(n).blockFormat().textIndent();
        };
        QCOMPARE(indent(1), tab);
        QCOMPARE(indent(2), tab);
        QCOMPARE(indent(3), 0);
        QCOMPARE(indent(4), 0);
        QCOMPARE(indent(5), tab);
        QCOMPARE(indent(6), tab);
        e.colors["verse"].indent = true;
        e.colors["voice"].indent = false;
        QVERIFY(e.mode(true));
        QCOMPARE(indent(3), tab);
        QCOMPARE(indent(4), tab);
        QCOMPARE(indent(5), 0);
        QCOMPARE(indent(6), tab);
        QVERIFY(e.mode(false));
        QCOMPARE(indent(0), 0);
        QCOMPARE(e.toPlainText().toUtf8(), original);
        QVERIFY(e.mode(true));
        QCOMPARE(f.b->bytes, original);
        QVERIFY(!f.b->dirty());
        const int start = e.document()->findBlockByNumber(5).position();
        e.range(start, start);
        QTest::keyClicks(&e, "X");
        QCOMPARE(indent(5), tab);
        QVERIFY(!f.b->bytes.contains('\t'));
        e.history(false);
        QCOMPARE(indent(5), 0);
        QCOMPARE(f.b->bytes, original);
    }
    void highlightHeight() {
        QWidget window; // Keep the editor narrow even under a maximising compositor.
        Fixture f("[emphasis]A     B[/emphasis]\n\n[verse]\n"
                  "A long verse that wraps several times inside a narrow window and reaches the "
                  "end.\n[/verse]");
        auto &e = f.e;
        e.colors["verse"] = {QColor("#003366"), 50};
        e.colors["emphasis"] = {QColor("#003366"), 50};
        e.setPageColor(Qt::white);
        e.setStyleSheet("QTextEdit { background:#ffffff; }");
        e.setParent(&window);
        e.resize(230, 550);
        window.resize(e.size());
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        for (int size : {14, 19}) {
            e.setFont(QFont("DejaVu Serif", size));
            auto pixmap = e.viewport()->grab();
            auto pixels = pixmap.toImage();
            const auto scale = pixmap.devicePixelRatio();
            auto check = [&](int x, QRect line) {
                auto pixel = [&](int y) {
                    return pixels.pixelColor(qRound(x * scale), qRound(y * scale));
                };
                QCOMPARE(pixel(line.top() + 1), QColor("#8099b3"));
                QVERIFY(pixel(line.top() + int(line.height() * 0.8)) != QColor(Qt::white));
                QCOMPARE(pixel(line.bottom()), QColor(Qt::white));
            };
            auto inlineBox = e.cursorRect(e.document()->find("A  "));
            check(inlineBox.left(), inlineBox);
            auto end = e.document()->find("end.");
            QVERIFY(!end.isNull());
            QVERIFY(end.block().layout()->lineCount() > 1);
            check(e.viewport()->width() - 12, e.cursorRect(end));
        }
        QVERIFY(!f.b->dirty());
    }
    void mapping() {
        QByteArray original = "[verse]\r\nA🙂[voice]é[/voice] \\[literal\\]\r\nNext\r\n[/verse]";
        Fixture f(original);
        auto &e = f.e;
        QVERIFY(e.isFormatted());
        QCOMPARE(e.view().text, "A🙂é [literal]\nNext");
        QCOMPARE(e.view().location(original, 2, 3), 3);
        QCOMPARE(e.view().location(original, 2, 10), 3);
        QVERIFY(!e.view().boundary(2));
        QVERIFY(!e.view().boundary(4));
        e.range(3, 5);
        auto fmt = e.textCursor().charFormat();
        QCOMPARE(fmt.toolTip(), "verse › voice");
        QVERIFY(!fmt.fontItalic());
        QVERIFY(fmt.underlineStyle() != QTextCharFormat::NoUnderline);
        QVERIFY(e.mode(false));
        QCOMPARE(e.selectedWords(), 1);
        QVERIFY(e.mode(true));
        QCOMPARE(e.textCursor().selectedText(), "é");
        e.goTo(3);
        QCOMPARE(e.textCursor().blockNumber(), 1);
        e.resize(220, 190);
        e.justify(true);
        QVERIFY(!f.b->dirty());
        QCOMPARE(f.b->bytes, original);
        QVERIFY(f.docs.sync(true, cancel).saved.empty());
    }
    void malformed() {
        for (QByteArray data :
             {"[missing]text[/missing]", "[voice]", "[voice][/voice]", "[voice]a\n \nb[/voice]",
              "x [pagebreak /]", "[image src=\"assets/images/../a\" alt=\"\" /]",
              "[quote]\n[pagebreak /]\n[/quote]", "[voice][emphasis]x[/voice][/emphasis]", "bad\\z",
              "[image src=\"assets/images/a\" alt=\"\" width=\"101%\" /]"}) {
            Fixture f(data);
            QVERIFY(!f.e.isFormatted());
            QCOMPARE(f.e.toPlainText().toUtf8(), data);
            QVERIFY(!f.e.mode(true));
            QCOMPARE(f.b->count(), -1);
            QCOMPARE(f.b->bytes, data);
        }
        Fixture f("text ]");
        f.e.moveCursor(QTextCursor::End);
        QTest::keyClick(&f.e, Qt::Key_Backspace);
        QVERIFY(f.e.mode(true));
        Projection p;
        QVERIFY(!p.parse(QByteArray(1, char(0xff)), f.docs.registry));
    }
    void styles() {
        Fixture f("[voice]green[/voice] lamp\n\nBlue");
        auto &e = f.e;
        e.range(0, 10);
        QVERIFY(e.toggle("voice"));
        QCOMPARE(f.b->bytes, "[voice]green lamp[/voice]\n\nBlue");
        QCOMPARE(f.docs.todayWords(), 0);
        e.range(2, 4);
        QVERIFY(e.toggle("voice"));
        QCOMPARE(f.b->bytes, "[voice]gr[/voice]ee[voice]n lamp[/voice]\n\nBlue");
        e.range(1, 8);
        QVERIFY(e.toggle("emphasis"));
        QCOMPARE(e.view().text, "green lamp\n\nBlue");
        e.range(5, 6);
        QVERIFY(!e.toggle("voice"));
        e.selectAll();
        QVERIFY(e.toggle("emphasis"));
        QVERIFY(f.b->bytes.contains("\n\n[emphasis]Blue"));
        QCOMPARE(f.docs.todayWords(), 0);
        while (!f.b->undo.empty())
            e.history(false);
        QVERIFY(!f.b->dirty());
        e.range(0, 0);
        QVERIFY(e.replace("!"));
        QVERIFY(f.b->bytes.startsWith("![voice]"));
        e.range(3, 3);
        QVERIFY(e.replace("!"));
        QVERIFY(f.b->bytes.startsWith("![voice]gr!"));
        e.range(1, 7);
        QVERIFY(e.replace(""));
        QCOMPARE(f.b->bytes, "! lamp\n\nBlue");
    }
    void blocks() {
        Fixture f("One\r\nline\r\n\r\nTwo");
        auto &e = f.e;
        e.range(2, 3);
        QVERIFY(e.toggle("quote"));
        QCOMPARE(f.b->bytes, "[quote]\r\nOne\r\nline\r\n[/quote]\r\n\r\nTwo");
        e.range(1, 1);
        QVERIFY(e.toggle("verse"));
        QCOMPARE(e.view().cells[1].blocks, QStringList({"quote", "verse"}));
        e.range(1, 1);
        QVERIFY(e.toggle("verse"));
        e.range(1, 1);
        QVERIFY(e.toggle("quote"));
        QVERIFY(!f.b->dirty());
        Fixture split("[voice]ab[/voice]");
        split.e.range(1, 1);
        QTest::keyClick(&split.e, Qt::Key_Return);
        QCOMPARE(split.e.view().text, "a\nb");
        QTest::keyClick(&split.e, Qt::Key_Return);
        QCOMPARE(split.b->bytes, "[voice]a[/voice]\n\n[voice]b[/voice]");
    }
    void paragraphEnter_data() {
        QTest::addColumn<bool>("raw");
        QTest::addColumn<QByteArray>("nl");
        QTest::newRow("formatted LF") << false << QByteArray("\n");
        QTest::newRow("formatted CRLF") << false << QByteArray("\r\n");
        QTest::newRow("raw LF") << true << QByteArray("\n");
        QTest::newRow("raw CRLF") << true << QByteArray("\r\n");
    }
    void paragraphEnter() {
        QFETCH(bool, raw);
        QFETCH(QByteArray, nl);
        Fixture f("First" + nl + nl + "Next");
        auto &e = f.e;
        if (raw)
            QVERIFY(e.mode(false));
        QTest::keyClick(&e, Qt::Key_End);
        QCOMPARE(e.textCursor().position(), 5);
        QTest::keyClick(&e, Qt::Key_Return);
        QCOMPARE(f.b->bytes, "First" + nl + nl + nl + "Next");
        QCOMPARE(e.textCursor().position(), 6);
        QCOMPARE(e.textCursor().blockNumber(), 1);
        QTest::keyClick(&e, Qt::Key_Enter);
        QCOMPARE(e.textCursor().position(), 7);
        e.remember();
        e.bind(&f.docs, scene, false);
        QCOMPARE(e.textCursor().position(), 7);
        QTest::keyClicks(&e, "X");
        QCOMPARE(f.b->bytes, "First" + nl + nl + "X" + nl + nl + "Next");
        e.history(false);
        QCOMPARE(e.textCursor().position(), 7);
    }
    void emptyQuotePairs() {
        Fixture f("");
        auto &e = f.e;
        QTest::keyClicks(&e, "\"\"");
        QCOMPARE(f.b->bytes, QByteArray("“”"));
        QTest::keyClick(&e, Qt::Key_Left);
        QTest::keyClicks(&e, "This is normal dialogue");
        QCOMPARE(f.b->bytes, QByteArray("“This is normal dialogue”"));
        QTest::keyClick(&e, Qt::Key_Right);
        QTest::keyClicks(&e, " ''");
        QCOMPARE(e.toPlainText(), "“This is normal dialogue” ‘’");
    }
    void dialogueQuotes() {
        Fixture f("");
        auto &e = f.e;
        QTest::keyClicks(&e, R"("This is normal dialogue")");
        QTest::keyClick(&e, Qt::Key_Return);
        QTest::keyClicks(&e, R"("This," he said, "is also normal dialogue")");
        QTest::keyClick(&e, Qt::Key_Return);
        QTest::keyClicks(&e, R"("This," he said, "is a long paragraph)");
        QTest::keyClick(&e, Qt::Key_Return);
        QTest::keyClicks(&e, R"("Because on this line the same speaker continues speaking.")");
        QTest::keyClick(&e, Qt::Key_Return);
        QTest::keyClicks(&e, R"(The man said, "Sometimes the author forgets to close the quotes.)");
        QTest::keyClick(&e, Qt::Key_Return);
        QTest::keyClick(&e, Qt::Key_Return);
        QTest::keyClicks(&e, R"("This is normal dialogue")");
        QCOMPARE(f.b->bytes,
                 QByteArray("“This is normal dialogue”\n"
                            "“This,” he said, “is also normal dialogue”\n"
                            "“This,” he said, “is a long paragraph\n"
                            "“Because on this line the same speaker continues speaking.”\n"
                            "The man said, “Sometimes the author forgets to close the quotes.\n\n"
                            "“This is normal dialogue”"));
    }
    void quoteSelectionAndApostrophe() {
        Fixture f("(Text) don't");
        auto &e = f.e;
        e.range(1, 5);
        QTest::keyClicks(&e, "\"Text\"");
        QCOMPARE(e.toPlainText(), "(“Text”) don't");
        e.range(12, 13);
        QTest::keyClicks(&e, "'");
        QCOMPARE(e.toPlainText(), "(“Text”) don’t");
    }
    void mixedQuoteInput() {
        Fixture f("[emphasis]Text[/emphasis]");
        auto &e = f.e;
        QTest::keyClicks(&e, "\"");
        e.moveCursor(QTextCursor::End);
        QTest::keyClicks(&e, "\" ");
        QCOMPARE(e.toPlainText(), "“Text” ");
        QMimeData paste;
        paste.setText("“Pasted,” “Text");
        QVERIFY(e.pasteData(paste));
        QTest::keyClicks(&e, "\" ");
        QCOMPARE(e.toPlainText(), "“Text” “Pasted,” “Text” ");
        QInputMethodEvent ime;
        ime.setCommitString(R"("'don't'")");
        QApplication::sendEvent(&e, &ime);
        QCOMPARE(e.toPlainText(), "“Text” “Pasted,” “Text” “‘don’t’”");
        auto bytes = f.b->bytes;
        e.history(false);
        QCOMPARE(e.toPlainText(), "“Text” “Pasted,” “Text” ");
        e.history(true);
        QCOMPARE(f.b->bytes, bytes);
        QVERIFY(e.mode(false));
        e.moveCursor(QTextCursor::End);
        QTest::keyClicks(&e, " \"'");
        QCOMPARE(f.b->bytes, bytes + " \"'");
    }
    void typing() {
        Fixture f("Start");
        auto &e = f.e;
        e.moveCursor(QTextCursor::End);
        QTest::keyClicks(&e, " [tag]");
        QCOMPARE(f.b->bytes, "Start \\[tag\\]");
        QCOMPARE(f.b->undo.size(), 1);
        e.history(false);
        QVERIFY(!f.b->dirty());
        e.history(true);
        QInputMethodEvent ime;
        ime.setCommitString("漢🙂");
        QApplication::sendEvent(&e, &ime);
        QCOMPARE(e.view().text, "Start [tag]漢🙂");
        QTest::keyClick(&e, Qt::Key_Backspace);
        QCOMPARE(e.view().text, "Start [tag]漢");
        QVERIFY(e.toggle("voice"));
        QVERIFY(!f.b->bytes.contains("[voice]"));
        QTest::keyClicks(&e, "X");
        QVERIFY(f.b->bytes.endsWith("[voice]X[/voice]"));
        QVERIFY(f.docs.sync(true, cancel).ok());
        QTest::keyClicks(&e, " word");
        e.history(false);
        QVERIFY(!f.b->dirty());
    }
    void clipboard() {
        Fixture f("[voice]hi there[/voice]");
        auto &e = f.e;
        e.range(0, 2);
        QScopedPointer<QMimeData> data(e.createMimeDataFromSelection());
        QCOMPARE(data->text(), "hi");
        QVERIFY(data->hasFormat(mime));
        e.moveCursor(QTextCursor::End);
        QVERIFY(e.pasteData(*data));
        QCOMPARE(f.b->bytes, "[voice]hi there[/voice][voice]hi[/voice]");
        QMimeData bad;
        bad.setText("[voice]\\");
        bad.setHtml("<i>extra</i>");
        bad.setData(mime, "{}");
        QVERIFY(e.pasteData(bad));
        QVERIFY(f.b->bytes.endsWith("\\[voice\\]\\\\"));
        bad.setData(mime, R"({"v":1,"source":"[unknown]a[/unknown]"})");
        QTimer::singleShot(20, [] {
            auto box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
            if (box)
                box->button(QMessageBox::Yes)->click();
        });
        QVERIFY(e.pasteData(bad));
        QVERIFY(f.b->bytes.endsWith("\\[voice\\]\\\\"));
        if (!qEnvironmentVariableIsSet("RUSTAAJA_TEST_NO_SEAT")) {
            e.range(0, 2);
            auto before = f.b->bytes;
            e.cut();
            QVERIFY(f.b->bytes != before);
            QCOMPARE(QApplication::clipboard()->text(), "hi");
            e.history(false);
            QCOMPARE(f.b->bytes, before);
        }
    }
    void markers() {
        Fixture f("[image alt=\"hidden ] prose\"\n src=\"assets/images/x.png\" width=\"80%\" "
                  "/]\n[pagebreak /]\nAfter");
        auto &e = f.e;
        QVERIFY(e.isFormatted());
        QCOMPARE(f.b->count(), 1);
        e.range(0, 1);
        QScopedPointer<QMimeData> data(e.createMimeDataFromSelection());
        QVERIFY(data->text().isEmpty());
        QVERIFY(data->hasFormat(mime));
        QVERIFY(!e.pasteData(*data));
        QVERIFY(!f.b->dirty());
        QVERIFY(e.replace({}));
        QVERIFY(!f.b->bytes.contains("alt="));
        e.history(false);
        QVERIFY(!f.b->dirty());
        e.moveCursor(QTextCursor::End);
        e.pageBreak();
        QVERIFY(f.b->bytes.endsWith("[pagebreak /]"));
        QCOMPARE(f.docs.todayWords(), 0);
    }
    void dailyWords() {
        Fixture f("One [voice]tw[/voice]o");
        auto &e = f.e;
        QCOMPARE(f.b->count(), 2);
        e.moveCursor(QTextCursor::End);
        QVERIFY(e.replace(" three"));
        QCOMPARE(f.docs.todayWords(), 1);
        QVERIFY(f.docs.sync(true, cancel).ok());
        QCOMPARE(f.docs.todayWords(), 1);
        e.history(false);
        QCOMPARE(f.docs.todayWords(), 0);
        e.history(true);
        QCOMPARE(f.docs.todayWords(), 1);
        e.selectAll();
        QVERIFY(e.replace("One"));
        QCOMPARE(f.docs.todayWords(), -1);
        QVERIFY(e.mode(false));
        e.moveCursor(QTextCursor::End);
        QTest::keyClicks(&e, "[");
        QCOMPARE(f.docs.todayWords(), -1);
        QVERIFY(f.docs.uncertain());
        QVERIFY(f.docs.sync(true, cancel).ok());
        QTest::keyClick(&e, Qt::Key_Backspace);
        QTest::keyClicks(&e, " other");
        QCOMPARE(f.docs.todayWords(), 0);
        QVERIFY(!f.docs.uncertain());
        put(f.d.filePath(scene), "External changes to file");
        QVERIFY(f.docs.sync(false, [](auto &, auto &) { return Decision::Discard; }).ok());
        QCOMPARE(f.docs.todayWords(), -1);
    }
    void tree() {
        Fixture f("[voice]One[/voice] two");
        put(f.d.filePath(other), "Another");
        put(f.d.filePath("manuscript/p/c/excluded.txt"), "excluded");
        put(f.d.filePath("structure.toml"),
            "[[parts]]\ndirectory='p'\ntitle='P'\n[[parts.chapters]]\ndirectory='c'\nscenes=['one."
            "txt','two.txt',{file='excluded.txt',enabled=false}]");
        put(f.d.filePath("book.toml"),
            "schema_version=1\n[book]\ntitle='T'\nauthor='A'\nlanguage='en'");
        Preview preview;
        Browser browser(f.d.path(), &preview);
        auto tree = browser.view();
        auto item = tree->currentIndex();
        tree->selectionModel()->select(item.parent(), QItemSelectionModel::Select);
        auto label = browser.findChild<QLabel *>("activeWords");
        QVERIFY(label);
        QTRY_COMPARE(label->text(), "3 active words");
        QVERIFY(preview.source->replace("Extra "));
        browser.updateSelectionCount();
        QCOMPARE(label->text(), "4 active words");
        put(f.d.filePath(other), "[missing]");
        browser.reload();
        browser.updateSelectionCount();
        QTRY_VERIFY(label->text().contains("incomplete"));
    }
    void comparison() {
        auto initial = peakKiB();
        QDir root(EXAMPLES "/wanderers-journal-2");
        ProjectFiles files(root.canonicalPath());
        Documents docs(files);
        QProcess cli;
        cli.setWorkingDirectory(root.canonicalPath());
        cli.start(REAL_CLI, {"stats", "--by-scene", "--format", "ndjson"});
        QVERIFY(cli.waitForFinished());
        QCOMPARE(cli.exitCode(), 0);
        Editor e;
        int seen = 0;
        qint64 sourceBytes = 0, maxBytes = 0;
        QElapsedTimer timer;
        timer.start();
        for (auto line : cli.readAllStandardOutput().split('\n')) {
            auto row = QJsonDocument::fromJson(line).object();
            if (row["event"] != "stats_row" || row["kind"] != "scene")
                continue;
            auto path = row["path"].toString();
            auto src = files.read(path, 8388608);
            sourceBytes += src.bytes.size();
            maxBytes = qMax<qint64>(maxBytes, src.bytes.size());
            auto &b = docs.load(path, src, true);
            e.bind(&docs, path, false);
            QVERIFY2(e.isFormatted(), qPrintable(path));
            QCOMPARE(b.count(), row["words"].toInt());
            QVERIFY(e.mode(false));
            QVERIFY(e.mode(true));
            QCOMPARE(b.bytes, src.bytes);
            ++seen;
        }
        QCOMPARE(seen, 60);
        qInfo() << "60 scenes and mode switches ms" << timer.elapsed() << "peak KiB before/after"
                << initial << peakKiB() << "total/largest bytes" << sourceBytes << maxBytes;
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
    SemanticTest suite;
    return QTest::qExec(&suite, argc, argv);
}
#include "semantic.moc"
