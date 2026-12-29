#include "app/browser.h"
#include "app/printview.h"
#include "app/window.h"
#include "project/art.h"
#include "project/styles.h"
#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPushButton>
#include <QSlider>
#include <QSpinBox>
#include <QTextBlock>
#include <QToolBar>
#include <QToolButton>
#include <QtTest>
using namespace rustaaja;
namespace {
const QString a = "manuscript/p/c/a.txt", b = "manuscript/p/c/b.txt",
              pdf = "export-profiles/print.toml", image = "assets/images/map.png";
const QByteArray source = R"([voice]Hi[/voice] \[voice\]
[image src="assets/images/map.png" alt="[voice]" /])";
void put(QString path, QByteArray bytes) {
    QVERIFY(QDir().mkpath(QFileInfo(path).path()));
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    QCOMPARE(f.write(bytes), bytes.size());
}
QByteArray png(QColor color) {
    QImage art(50, 20, QImage::Format_RGB32);
    art.fill(color);
    QBuffer data;
    data.open(QIODevice::WriteOnly);
    if (!art.save(&data, "PNG"))
        return {};
    return data.data();
}
struct Fixture {
    QTemporaryDir d;
    ProjectFiles files;
    Fixture() : files(d.path()) {
        put(d.filePath("book.toml"),
            "schema_version=1\n[book]\ntitle='Book'\nauthor='Writer'\nlanguage='en'");
        put(d.filePath("markup.toml"),
            "[tags.voice]\nkind='inline'\n[tags.poem]\nkind='block'\nwhitespace='preserve-lines'");
        put(d.filePath("structure.toml"),
            "[[parts]]\ndirectory='p'\ntitle='P'\n[[parts.chapters]]\ndirectory='c'\nscenes=['a."
            "txt',{file='b.txt',enabled=false}]\n[[backmatter]]\ndirectory='end'\ntitle='End'"
            "\nscenes=['z.txt']");
        put(d.filePath(a), source);
        for (QString path : QStringList{b, "dedication.txt", "backmatter/end/z.txt",
                                        "manuscript/p/c/loose.txt", "other-files/n.txt"})
            put(d.filePath(path), "Top\r\n[voice]Word[/voice]");
        put(d.filePath(pdf), R"(target="pdf"
# preserve this comment
[body]
font_size="14pt"
line_height="1.25em"
[styles.voice]
italic=true
weight="bold"
[styles.poem]
alignment="center"
spacing_before="1em"
[image_overrides]
"assets/images/map.png"="assets/images/alt.png"
)");
        put(d.filePath("export-profiles/e.toml"), "target='epub'\n[styles.voice]\nitalic=true");
    }
    QByteArray read(QString path) { return files.read(path, 8388608).bytes; }
};
Style renamed{"speech", false, false, QColor("#254577")};
} // namespace
class ToolTest : public QObject {
    Q_OBJECT
  private slots:
    void rename() {
        Fixture f;
        Documents docs(f.files);
        docs.load(a, f.files.read(a, 1000), true);
        QVERIFY(docs.edit(a, 0, 0, "More "));
        StylePlan p;
        p.prepare(f.files, docs, "voice", renamed);
        QCOMPARE(p.error, QString());
        QCOMPARE(p.references.size(), 5);
        QCOMPARE(p.commit(f.files, docs), QString());
        QCOMPARE(f.read(a), "More [speech]Hi[/speech] \\[voice\\]\n[image "
                            "src=\"assets/images/map.png\" alt=\"[voice]\" /]");
        QCOMPARE(f.read(b), "Top\r\n[speech]Word[/speech]");
        QVERIFY(f.read("other-files/n.txt").contains("[voice]"));
        QVERIFY(f.read(pdf).contains("[styles.speech]"));
        QVERIFY(f.read(pdf).contains("# preserve this comment"));
        QVERIFY(f.read(pdf).contains("italic=true"));
        QVERIFY(!docs.undo(a));
        QVERIFY(!docs.find(a)->dirty());
        QCOMPARE(docs.todayWords(), 1);
        QString error;
        QCOMPARE(styles(f.files, docs, error)["speech"].color, renamed.color);
        p.prepare(f.files, docs, "speech", {"loud", false, false, renamed.color});
        QCOMPARE(p.commit(f.files, docs), QString());
        auto palette = editorColors(f.files, error);
        QVERIFY(!palette.contains("speech"));
        QCOMPARE(palette["loud"].color, renamed.color);
    }
    void highlightOpacity() {
        Fixture f;
        Documents docs(f.files);
        const QString path = ".rustaaja-gui/colors.toml";
        put(f.d.filePath(path), "voice = '#643214'");
        QString error;
        auto colors = editorColors(f.files, error);
        QVERIFY(error.isEmpty());
        QCOMPARE(colors["voice"].opacity, 70);
        QCOMPARE(colors["voice"].background("voice", Qt::black), QColor("#46230e"));
        StylePlan p;
        p.prepare(f.files, docs, "poem", {"poem", true, true, {}, 0}, false);
        QCOMPARE(p.error, QString());
        QCOMPARE(p.changes.keys(), QStringList{path});
        QCOMPARE(p.commit(f.files, docs), QString());
        colors = editorColors(f.files, error);
        QVERIFY(error.isEmpty());
        QVERIFY(!colors["poem"].color.isValid());
        QCOMPARE(colors["poem"].background("poem", Qt::white), QColor(Qt::white));
        QCOMPARE(colors["voice"].opacity, 70);
        p.prepare(f.files, docs, "voice", {"voice", false, false, renamed.color, 100}, false);
        QCOMPARE(p.changes.keys(), QStringList{path});
        QCOMPARE(p.commit(f.files, docs), QString());
        colors = editorColors(f.files, error);
        QCOMPARE(colors["voice"].background("voice", Qt::black), renamed.color);
        QCOMPARE(colors["poem"].opacity, 0);
        put(f.d.filePath(path), "[voice]\nopacity = 101");
        editorColors(f.files, error);
        QVERIFY(!error.isEmpty());
    }
    void definitions() {
        Fixture f;
        Documents docs(f.files);
        StylePlan p;
        p.prepare(f.files, docs, "", {"verse", true, true, {}});
        QCOMPARE(p.commit(f.files, docs), QString());
        QVERIFY(f.read(pdf).contains("[styles.verse]"));
        QVERIFY(f.read("export-profiles/e.toml").contains("[styles.verse]"));
        QString msg;
        QVERIFY(styles(f.files, docs, msg)["verse"].lines);
        p.prepare(f.files, docs, "verse", {});
        QCOMPARE(p.commit(f.files, docs), QString());
        QVERIFY(!f.read(pdf).contains("verse"));
        QVERIFY(!f.read("markup.toml").contains("verse"));
        p.prepare(f.files, docs, "", renamed, false);
        QCOMPARE(p.warnings.size(), 2);
        QCOMPARE(p.commit(f.files, docs), QString());
        QVERIFY(!f.read(pdf).contains("speech"));
    }
    void blocked() {
        Fixture f;
        Documents docs(f.files);
        StylePlan plan;
        for (auto name : {"image", "pagebreak", "poem", "Ü", "a.b"}) {
            plan.prepare(f.files, docs, "voice", {name, false, false, {}});
            QVERIFY(!plan.error.isEmpty());
        }
        plan.prepare(f.files, docs, "voice", {});
        QCOMPARE(plan.references.size(), 5);
        QVERIFY(!plan.commit(f.files, docs).isEmpty());
        plan.prepare(f.files, docs, "voice", {"voice", true, false, {}});
        QVERIFY(plan.error.contains("use"));
        put(f.d.filePath(b), "[voice]bad");
        plan.prepare(f.files, docs, "voice", renamed);
        QVERIFY(plan.error.contains(b));
        QCOMPARE(f.read(a), source);
    }
    void previousHistory() {
        Fixture f;
        put(f.d.filePath(b), "Plain");
        Documents docs(f.files);
        docs.load(a, f.files.read(a, 1000), true);
        docs.load(b, f.files.read(b, 1000), true);
        QVERIFY(docs.edit(b, 0, 0, "More "));
        QVERIFY(docs.edit(a, 0, 17, "Hi"));
        StylePlan p;
        p.prepare(f.files, docs, "voice", renamed);
        QCOMPARE(p.commit(f.files, docs), QString());
        QVERIFY(!docs.undo(a));
        QVERIFY(f.read(a).startsWith("Hi "));
        QVERIFY(docs.undo(b));
    }
    void rollback() {
        Fixture f;
        auto initial = f.read(pdf);
        ProjectFiles fail(f.d.path(), [](QString path) -> QString {
            return path == "markup.toml" ? "injected" : "";
        });
        Documents docs(fail);
        auto &buf = docs.load(a, fail.read(a, 1000), true);
        StylePlan plan;
        plan.prepare(fail, docs, "voice", renamed);
        QVERIFY(docs.edit(a, 0, 0, "X"));
        QVERIFY(plan.commit(fail, docs).contains(a));
        plan.prepare(fail, docs, "voice", renamed);
        QVERIFY(plan.commit(fail, docs).contains("injected"));
        QCOMPARE(f.read(a), source);
        QCOMPARE(f.read(pdf), initial);
        QCOMPARE(buf.bytes, "X" + source);
        QVERIFY(docs.undo(a));
        QCOMPARE(buf.saved, fail.read(a, 1000));
    }
    void copyArt() {
        Fixture f;
        QTemporaryDir outside;
        auto ext = outside.filePath("map.png");
        auto bytes = png(Qt::blue);
        put(ext, bytes);
        Illustration pic{image, "A \"quote\" \\ [voice]", "caption"};
        QCOMPARE(pic.prepare(f.files, ext), QString());
        QCOMPARE(f.read(image), bytes);
        QVERIFY(!pic.prepare(f.files, ext).isEmpty());
        QCOMPARE(pic.prepare(f.files), QString());
        Projection map;
        QVERIFY(map.parse(pic.directive(), {}));
        QCOMPARE(map.images[0]["alt"], pic.alt);
        pic.width = 101;
        QVERIFY(pic.directive().isEmpty());
        pic.layout = Illustration::FullPage;
        pic.crop = "top";
        QVERIFY(!pic.directive().contains("caption"));
        QVERIFY(!pic.directive().contains("width"));
        pic.layout = Illustration::FullPageFit;
        pic.width = 75;
        auto fit = pic.directive();
        QVERIFY(fit.contains("layout=\"fullpage-fit\""));
        QVERIFY(fit.contains("width=\"75%\""));
        QVERIFY(!fit.contains("crop") && !fit.contains("caption"));
        QVERIFY(map.parse(fit, {}));
        QCOMPARE(map.images[0]["layout"], "fullpage-fit");
        for (auto attr : {"crop=\"top\"", "caption=\"test\""}) {
            auto invalid = fit;
            invalid.replace("/]", QByteArray(attr) + " /]");
            QVERIFY(!map.parse(invalid, {}));
        }
        pic.width = 101;
        QVERIFY(pic.directive().isEmpty());
        pic.width = 75;
        Preview preview;
        Browser browser(f.d.path(), &preview);
        auto e = preview.source;
        QVERIFY(e->insertDirective(pic.directive()));
        QCOMPARE(e->view().assets.size(), 2);
        e->history(false);
        QCOMPARE(browser.documents.find(a)->bytes, source);
        QCOMPARE(f.read(image), bytes);
        pic.path = "assets/images/../escape.png";
        QVERIFY(pic.directive().isEmpty());
        put(ext, "bad");
        pic.path = image;
        QVERIFY(!pic.prepare(f.files, ext).isEmpty());
    }
    void preview() {
        Fixture f;
        put(f.d.filePath(image), png(Qt::red));
        put(f.d.filePath("assets/images/alt.png"), png(Qt::blue));
        Preview viewer;
        Browser tree(f.d.path(), &viewer);
        PrintView preview(tree, nullptr);
        preview.present();
        auto v = preview.findChild<QTextEdit *>();
        QVERIFY(v->isReadOnly());
        QVERIFY(!preview.isModal());
        QCOMPARE(preview.findChild<QComboBox *>()->count(), 1);
        auto c = v->document()->find("Hi");
        QVERIFY(!c.isNull());
        QVERIFY(c.charFormat().fontItalic());
        QCOMPARE(c.charFormat().fontWeight(), QFont::Bold);
        QCOMPARE(c.charFormat().fontPointSize(), 14.);
        c.movePosition(QTextCursor::End);
        auto fmt = c.charFormat().toImageFormat();
        QCOMPARE(fmt.toolTip(), "assets/images/alt.png");
        auto art =
            v->document()->resource(QTextDocument::ImageResource, QUrl(fmt.name())).value<QImage>();
        QCOMPARE(art.pixelColor(0, 0), QColor(Qt::blue));
        QCOMPARE(fmt.width() / fmt.height(), 2.5);
        QVERIFY(tree.reveal(b));
        QTRY_VERIFY(v->toPlainText().contains("Word"));
        QVERIFY(viewer.source->replace("Edit "));
        QTRY_VERIFY(v->toPlainText().contains("Edit"));
        preview.close();
        preview.present();
        QCOMPARE(f.read(a), source);
        QVERIFY(tree.documents.find(b)->dirty());
    }
    void dialogs() {
        Fixture f;
        put(f.d.filePath(image), png(Qt::red));
        Window w(f.d.filePath("no-cli"));
        QVERIFY(w.openProject(f.d.path()));
        auto e = w.findChild<RawEdit *>();
        QVERIFY(e->isFormatted());
        QAction *viewAction = nullptr;
        for (auto action : w.findChildren<QAction *>())
            if (action->text() == "Approximate print preview…")
                viewAction = action;
        QVERIFY(viewAction);
        auto menu = qobject_cast<QMenu *>(viewAction->parent());
        QVERIFY(menu);
        QCOMPARE(menu->title(), "&Project");
#ifdef RUSTAAJA_LOCAL_PROOFREADING
        QCOMPARE(menu->actions().size(), 4);
        QCOMPARE(menu->actions().at(2)->text(), "Proofreading…");
#else
        QCOMPARE(menu->actions().size(), 3);
#endif
        QCOMPARE(menu->actions().first()->text(), "Manage styles…");
        QCOMPARE(menu->actions().at(1), viewAction);
        QTRY_COMPARE(menu->actions().last()->text(), "Refresh project");
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        auto bar = w.findChild<QToolBar *>("formatBar");
        QVERIFY(bar);
        auto button = w.findChild<QToolButton *>("previewButton");
        QVERIFY(button && button->isVisible());
        QCOMPARE(button->defaultAction(), viewAction);
        auto prev = w.findChild<QToolButton *>("previousSpelling");
        auto next = w.findChild<QToolButton *>("nextSpelling");
        auto mode = w.findChild<QPushButton *>("editorMode");
        QVERIFY(prev && prev->isVisible() && next && next->isVisible() && mode &&
                mode->isVisible());
        QCOMPARE(prev->text(), "←");
        QCOMPARE(next->text(), "→");
        QVERIFY(!w.findChild<QLabel *>("filePath")->isVisible());
        auto center = [&w](QWidget *widget) { return widget->mapTo(&w, widget->rect().center()); };
        QVERIFY(center(button).x() < center(prev).x());
        QVERIFY(center(prev).x() < center(next).x());
        QVERIFY(center(next).x() < center(mode).x());
        for (auto control : QList<QWidget *>{prev, next, mode})
            QVERIFY(qAbs(center(control).y() - center(button).y()) <= 2);
        QVERIFY(!w.findChild<QDialog *>("printPreview"));
        viewAction->trigger();
        auto print = w.findChild<QDialog *>("printPreview");
        QVERIFY(print && print->isVisible());
        print->close();
        QTest::mouseClick(button, Qt::LeftButton);
        QVERIFY(print->isVisible());
        QCOMPARE(w.findChildren<QDialog *>("printPreview").size(), 1);
        print->close();
        QAction *manage = nullptr;
        for (auto action : w.findChildren<QAction *>())
            if (action->text() == "Manage styles…")
                manage = action;
        QVERIFY(manage);
        QTimer watchdog;
        connect(&watchdog, &QTimer::timeout, &w, [] {
            if (auto d = qobject_cast<QDialog *>(QApplication::activeModalWidget()))
                d->reject();
        });
        watchdog.start(3000);
        QTimer::singleShot(0, &w, [&] {
            auto d = QApplication::activeModalWidget();
            QVERIFY(d);
            d->findChild<QComboBox *>("existingStyle")->setCurrentText("voice");
            for (auto button : d->findChildren<QPushButton *>())
                if (button->text() == "Delete style")
                    button->click();
            auto list = d->findChild<QListWidget *>();
            QCOMPARE(list->count(), 5);
            auto found = list->findItems(b, Qt::MatchStartsWith);
            QCOMPARE(found.size(), 1);
            list->itemClicked(found.first());
        });
        manage->trigger();
        QCOMPARE(e->filename(), b);
        QCOMPARE(e->textCursor().selectedText(), "voice");
        QTimer::singleShot(0, &w, [&] {
            auto d = QApplication::activeModalWidget();
            QVERIFY(d);
            d->findChild<QComboBox *>("existingStyle")->setCurrentText("voice");
            d->findChild<QLineEdit *>("tagName")->setText("speech");
            auto color = d->findChild<QLineEdit *>("editorColor");
            QCOMPARE(color->text(), EditorHighlight{}.base("speech", false).name());
            auto opacity = d->findChild<QSpinBox *>("highlightOpacity");
            QCOMPARE(opacity->value(), 70);
            auto pick = d->findChild<QPushButton *>("chooseColor");
            QVERIFY(pick && !pick->icon().isNull());
            QTimer::singleShot(0, &w, [] {
                auto picker = qobject_cast<QColorDialog *>(QApplication::activeModalWidget());
                QVERIFY(picker);
                picker->setCurrentColor(renamed.color);
                picker->accept();
            });
            pick->click();
            QCOMPARE(color->text(), renamed.color.name());
            d->findChild<QSlider *>()->setValue(50);
            QCOMPARE(opacity->value(), 50);
            QTimer::singleShot(0, &w, [] {
                auto box = QApplication::activeModalWidget();
                QVERIFY(box);
                QCOMPARE(box->windowTitle(), "Review style changes");
                box->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Save)->click();
            });
            d->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Save)->click();
        });
        manage->trigger();
        QCOMPARE(e->filename(), b);
        QVERIFY(e->toPlainText().contains("[speech]Word"));
        QVERIFY(e->mode(true));
        auto word = e->document()->find("Word");
        QCOMPARE(word.charFormat().background().color(), QColor("#13233c"));
        QTimer::singleShot(0, &w, [] {
            auto d = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            QVERIFY(d);
            d->findChild<QComboBox *>("existingStyle")->setCurrentText("speech");
            QCOMPARE(d->findChild<QLineEdit *>("editorColor")->text(), renamed.color.name());
            QCOMPARE(d->findChild<QSpinBox *>("highlightOpacity")->value(), 50);
            auto indent = d->findChild<QCheckBox *>("editorIndent");
            QVERIFY(indent && indent->isChecked());
            indent->click();
            d->findChild<QLineEdit *>("editorColor")->setText("#336699");
            d->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Save)->click();
            QCOMPARE(d->result(), int(QDialog::Accepted));
        });
        manage->trigger();
        QString error;
        QCOMPARE(editorColors(f.files, error)["speech"].color, QColor("#336699"));
        QCOMPARE(e->document()->find("Word").blockFormat().textIndent(), 0);
        QTimer::singleShot(0, &w, [] {
            auto d = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            QVERIFY(d);
            auto choice = d->findChild<QComboBox *>("existingStyle");
            auto indent = d->findChild<QCheckBox *>("editorIndent");
            choice->setCurrentText("speech");
            QVERIFY(!indent->isChecked());
            choice->setCurrentText("poem");
            QVERIFY(!indent->isChecked());
            indent->click();
            d->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Save)->click();
            QCOMPARE(d->result(), int(QDialog::Accepted));
        });
        manage->trigger();
        QCOMPARE(editorColors(f.files, error)["poem"].indent, std::optional<bool>(true));
        e->moveCursor(QTextCursor::Start);
        QTimer::singleShot(0, &w, [] {
            auto d = QApplication::activeModalWidget();
            QVERIFY(d);
            auto asset = d->findChild<QComboBox *>("imageAsset");
            auto layout = d->findChild<QComboBox *>("imageLayout");
            auto insert = d->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok);
            QVERIFY(asset && layout && insert);
            QCOMPARE(layout->currentIndex(), int(Illustration::FullPage));
            QVERIFY(!d->findChild<QSpinBox *>()->isEnabled());
            QVERIFY(!insert->isEnabled());
            asset->setCurrentText(image);
            QVERIFY(insert->isEnabled());
            insert->click();
        });
        auto imageAction = bar->actions().last();
        QCOMPARE(imageAction->text(), "Insert image…");
        QTest::mouseClick(bar->widgetForAction(imageAction), Qt::LeftButton);
        QCOMPARE(e->view().assets, QStringList{image});
        QVERIFY(e->mode(false));
        QVERIFY(e->toPlainText().contains(R"(layout="fullpage" crop="center")"));
        QVERIFY(e->mode(true));
        e->history(false);
        QCOMPARE(e->view().assets.size(), 0);
        QVERIFY(w.close());
    }
    void blockPreview() {
        Fixture f;
        put(f.d.filePath(a), "[poem]\nFirst\nSecond\n[/poem]");
        Preview viewer;
        Browser tree(f.d.path(), &viewer);
        PrintView preview(tree, nullptr);
        preview.present();
        auto v = preview.findChild<QTextEdit *>();
        QCOMPARE(v->toPlainText(), "First\nSecond");
        auto block = v->document()->firstBlock().blockFormat();
        QCOMPARE(block.alignment(), Qt::AlignHCenter);
        QVERIFY(block.topMargin() > 0);
        QVERIFY(viewer.source->mode(false));
        viewer.source->insertPlainText("[bad]");
        QTRY_VERIFY(v->toPlainText().isEmpty());
    }
    void publicNovel() {
        QTemporaryDir d;
        ProjectFiles original(QDir(EXAMPLES "/wanderers-journal-2").canonicalPath());
        auto inventory = original.scan();
        for (auto i = inventory.entries.cbegin(); i != inventory.entries.cend(); ++i) {
            if (i->type != Entry::File)
                continue;
            QVERIFY(QDir().mkpath(QFileInfo(d.filePath(i.key())).path()));
            QVERIFY(QFile::copy(original.path() + "/" + i.key(), d.filePath(i.key())));
        }
        ProjectFiles files(d.path());
        Documents docs(files);
        StylePlan plan;
        plan.prepare(files, docs, "emphasis", renamed);
        QCOMPARE(plan.error, QString());
        QVERIFY(plan.references.size() > 10);
        qInfo() << "References" << plan.references.size() << "writes" << plan.changes.size();
        QCOMPARE(plan.commit(files, docs), QString());
        plan.prepare(files, docs, "", {"aside", true, true, {}});
        QCOMPARE(plan.commit(files, docs), QString());
        QProcess cli;
        cli.setWorkingDirectory(d.path());
        cli.start(REAL_CLI, {"validate", "--all-export-profiles"});
        QVERIFY(cli.waitForFinished());
        QVERIFY2(cli.exitCode() == 0, cli.readAllStandardError());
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
    ToolTest suite;
    return QTest::qExec(&suite, argc, argv);
}
#include "tools.moc"
