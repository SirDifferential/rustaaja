#include "app/review.h"
#include "app/browser.h"
#include "app/window.h"
#include <QCheckBox>
#include <QComboBox>
#include <QFileDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QTreeWidget>
#include <QtTest>
using namespace rustaaja;
namespace {
const QString chapter = "manuscript/part-one/chapter-one/";
const QString first = chapter + "scene-one.txt";
const QByteArray source = "Ω😀\r\n[emphasis]the[/emphasis] the";
const QString id = "1798481616565499791-120";
void put(const QString &path, const QByteArray &data) {
    QVERIFY(QDir().mkpath(QFileInfo(path).path()));
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    QCOMPARE(f.write(data), data.size());
}
QByteArray read(const QString &path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return f.readAll();
}
QString digest(const QString &text) {
    auto data = QJsonDocument(QJsonArray{text}).toJson(QJsonDocument::Compact);
    return QCryptographicHash::hash(data.mid(1, data.size() - 2), QCryptographicHash::Sha256)
        .toHex();
}
QJsonObject scene(const QString &path, const QByteArray &bytes) {
    return {{"path", path},
            {"revision", digest(QString::fromUtf8(bytes))},
            {"registered", path == first},
            {"screened", 1},
            {"windows", 1},
            {"groups_done", 1},
            {"retries", 0},
            {"targets", QJsonObject{}},
            {"candidates", QJsonObject{}},
            {"verified", QJsonArray{}},
            {"unresolved", QJsonArray{}},
            {"findings", QJsonArray{}}};
}
void click(QTreeWidget *list, int index) {
    auto item = list->topLevelItem(index);
    QVERIFY(item);
    list->scrollToItem(item);
    QTest::mouseClick(list->viewport(), Qt::LeftButton, Qt::NoModifier,
                      list->visualItemRect(item).center());
}
void confirm(QString text) {
    QTimer::singleShot(0, qApp, [text] {
        auto dialog = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
        QVERIFY(dialog);
        for (auto b : dialog->buttons())
            if (b->text() == text) {
                b->click();
                return;
            }
        dialog->reject();
        QFAIL("Expected confirmation button");
    });
}
} // namespace
class ReviewTest : public QObject {
    Q_OBJECT
    QTemporaryDir root;
    QString book = root.filePath("book");
    QString report = root.filePath("rustaaja/proofreading/" + id + "/report.json");
    QJsonObject data;
  private slots:
    void initTestCase() {
        QVERIFY(root.isValid());
        qputenv("XDG_STATE_HOME", root.path().toUtf8());
        QCOMPARE(QProcess::execute(REAL_CLI, {"init", book}), 0);
        put(book + "/" + first, source);
        for (auto name : {"clean", "pending", "skipped"})
            put(book + "/" + chapter + name + ".txt", "test");
        auto s = scene(first, source);
        QJsonObject hit{{"start_byte", source.indexOf("the")},
                        {"end_byte", source.size()},
                        {"line", 2},
                        {"column", 11},
                        {"paragraph", 0},
                        {"quote", "the the"},
                        {"check", "repeated-article"},
                        {"reason", "Check repeated articles."},
                        {"uncertain", true}};
        s["findings"] = QJsonArray{hit};
        auto pending = scene(chapter + "pending.txt", "test");
        pending["candidates"] = QJsonObject{{"0", QJsonArray{0}}};
        data = {{"version", 1},
                {"run_id", id},
                {"status", "partial"},
                {"elapsed_seconds", 3700},
                {"groups", QJsonArray{QJsonArray{"repeated-article"}}},
                {"project_id", digest(book)},
                {"scenes", QJsonArray{s, scene(chapter + "clean.txt", "test"), pending}}};
    }
    void selectedFile() {
        auto other = data;
        other["project_id"] = "container";
        auto file = root.filePath(".local/state/rustaaja/proofreading/" + id + "/report.json");
        put(file, QJsonDocument(other).toJson());
        Preview preview;
        Browser browser(book, &preview);
        ReviewDialog d(browser, nullptr);
        d.present(REAL_CLI);
        auto open = d.findChild<QPushButton *>("openReport");
        auto local = d.findChild<QPushButton *>("localRuns");
        auto list = d.findChild<QTreeWidget *>("reviewFindings");
        auto correct = d.findChild<QPushButton *>("correct");
        QTRY_VERIFY(open->isEnabled());
        auto runs = d.findChild<QComboBox *>("reviewRuns");
        QCOMPARE(runs->count(), 0);
        QTimer::singleShot(0, qApp, [file] {
            auto picker = qobject_cast<QFileDialog *>(QApplication::activeModalWidget());
            QVERIFY(picker);
            auto field = picker->findChild<QLineEdit *>("fileNameEdit");
            QVERIFY(field);
            field->setText(file);
            QMetaObject::invokeMethod(picker, "accept");
        });
        open->click();
        QTRY_VERIFY(local->isVisible());
        QCOMPARE(list->topLevelItemCount(), 1);
        QVERIFY(!d.findChild<QPushButton *>("deleteRun")->isVisible());
        click(list, 0);
        QCOMPARE(preview.source->textCursor().selectedText(), "the the");
        correct->click();
        QTRY_COMPARE(list->topLevelItem(0)->text(3), "Correct finding");
        QCOMPARE(list->topLevelItemCount(), 1);
        QVERIFY(QFileInfo::exists(QFileInfo(file).dir().filePath("review.json")));
        local->click();
        QTRY_VERIFY(!local->isVisible());
        QCOMPARE(runs->count(), 0);
        QTRY_VERIFY(open->isEnabled());
    }
    void workflow() {
        const auto snapshot = QJsonDocument(data).toJson();
        put(report, snapshot);
        Window window(REAL_CLI);
        QVERIFY(window.openProject(book));
        window.show();
        QAction *open = nullptr;
        for (auto action : window.findChildren<QAction *>())
            if (action->text() == "Proofreading…")
                open = action;
        QVERIFY(open);
        open->trigger();
        auto d = window.findChild<ReviewDialog *>();
        QVERIFY(d && d->isVisible() && !d->isModal());
        auto tree = d->findChild<QTreeWidget *>("reviewTree");
        auto list = d->findChild<QTreeWidget *>("reviewFindings");
        auto runs = d->findChild<QComboBox *>("reviewRuns");
        auto summary = d->findChild<QLabel *>("reviewSummary");
        auto coverage = d->findChild<QLabel *>("reviewCoverage");
        auto notice = d->findChild<QLabel *>("reviewNotice");
        auto correct = d->findChild<QPushButton *>("correct");
        auto reopen = d->findChild<QPushButton *>("reopenFinding");
        auto remove = d->findChild<QPushButton *>("deleteRun");
        auto e = window.findChild<RawEdit *>();
        QVERIFY(tree && list && runs && summary && coverage && correct && reopen && remove && e);
        QTRY_COMPARE(list->topLevelItemCount(), 1);
        QVERIFY(runs->currentText().contains("1h 1m 40s"));
        QVERIFY(summary->text().contains("1 pending"));
        QVERIFY2(coverage->text().contains("75.0% (3/4)"), qPrintable(coverage->text()));
        auto status = [tree](const QString &file) {
            for (QTreeWidgetItemIterator it(tree); *it; ++it)
                if ((*it)->data(0, Qt::UserRole).toString() == file)
                    return (*it)->text(1);
            return QString();
        };
        QCOMPARE(status(chapter + "clean.txt"), "Clean");
        QCOMPARE(status(chapter + "pending.txt"), "Incomplete");
        QCOMPARE(status(chapter + "skipped.txt"), "Not scanned");
        QCOMPARE(status(first), "1 open");
        click(list, 0);
        QVERIFY(d->isVisible() && e->isFormatted());
        QCOMPARE(e->textCursor().selectedText(), "the the");
        correct->click();
        QTRY_COMPARE(list->topLevelItem(0)->text(3), "Correct finding");
        QCOMPARE(list->topLevelItemCount(), 1);
        QCOMPARE(status(first), "Reviewed");
        QCOMPARE(read(report), snapshot);
        QCOMPARE(read(book + "/" + first), source);
        d->close();
        open->trigger();
        QTRY_VERIFY(runs->isEnabled());
        QCOMPARE(window.findChildren<ReviewDialog *>().size(), 1);
        QCOMPARE(list->topLevelItemCount(), 1);
        QCOMPARE(list->topLevelItem(0)->text(3), "Correct finding");
        QVERIFY(runs->currentText().contains("0/1 unreviewed"));
        click(list, 0);
        QVERIFY(!correct->isEnabled());
        auto filter = d->findChild<QCheckBox *>("correctOnly");
        auto resolve = d->findChild<QPushButton *>("resolveFinding");
        filter->click();
        QCOMPARE(status(first), "1 open");
        click(list, 0);
        QVERIFY(resolve->isEnabled());
        resolve->click();
        QTRY_COMPARE(list->topLevelItemCount(), 0);
        QCOMPARE(status(first), "None pending");
        d->close();
        open->trigger();
        QTRY_VERIFY(runs->isEnabled());
        QVERIFY(filter->isChecked());
        QCOMPARE(list->topLevelItemCount(), 0);
        filter->click();
        QCOMPARE(list->topLevelItemCount(), 1);
        QCOMPARE(list->topLevelItem(0)->text(3), "Correct · resolved");
        click(list, 0);
        QVERIFY(!resolve->isEnabled());
        reopen->click();
        QTRY_COMPARE(list->topLevelItem(0)->text(3), "Correct finding");
        QCOMPARE(read(report), snapshot);
        QCOMPARE(read(book + "/" + first), source);
        d->findChild<QPushButton *>("false-positive")->click();
        QTRY_COMPARE(list->topLevelItem(0)->text(3), "False positive");
        d->findChild<QPushButton *>("intentional")->click();
        QTRY_COMPARE(list->topLevelItem(0)->text(3), "Intentional");
        QVERIFY(reopen->isEnabled());
        reopen->click();
        QTRY_VERIFY(runs->isEnabled());
        QCOMPARE(status(first), "1 open");
        QVERIFY(e->mode(false));
        click(list, 0);
        QCOMPARE(e->textCursor().selectedText(), "the[/emphasis] the");
        QVERIFY(e->mode(true));
        e->moveCursor(QTextCursor::Start);
        QVERIFY(e->replace("change "));
        click(list, 0);
        QCOMPARE(e->textCursor().selectedText(), "the the");
        QVERIFY(notice->text().startsWith("Relocated"));
        e->moveCursor(QTextCursor::Start);
        QVERIFY(e->replace("the the "));
        click(list, 0);
        QVERIFY(!e->textCursor().hasSelection());
        QVERIFY(notice->text().startsWith("Stale"));
        e->history(false);
        e->history(false);
        QCOMPARE(e->view().text, QString("Ω😀\nthe the"));
        confirm("Cancel");
        remove->click();
        QVERIFY(QFileInfo::exists(report));
        confirm("Delete run");
        remove->click();
        QTRY_COMPARE(runs->count(), 0);
        QVERIFY(!QFileInfo::exists(QFileInfo(report).absolutePath()));
        QCOMPARE(read(book + "/" + first), source);
        window.close();
    }
    void overnightCoverage() {
        auto r = data;
        auto part = r["scenes"].toArray().at(0).toObject();
        part["windows"] = 2;
        part["groups_done"] = 0;
        auto clean = scene(chapter + "clean.txt", "test");
        auto moved = scene(chapter + "old.txt", "test");
        QJsonObject progress{{"first", QJsonArray{0}},   {"second", QJsonArray{}},
                             {"reviewed", QJsonArray{}}, {"attempts", QJsonObject{}},
                             {"gaps", QJsonObject{}},    {"changes", 0},
                             {"by_check", QJsonObject{}}};
        part["overnight"] = moved["overnight"] = progress;
        progress["gaps"] = QJsonObject{{"repeat-0", "Worker stopped"}};
        clean["overnight"] = progress;
        r["overnight"] = QJsonObject{};
        r["scenes"] = QJsonArray{part, clean, moved};
        put(report, QJsonDocument(r).toJson());
        Preview preview;
        Browser browser(book, &preview);
        ReviewDialog d(browser, nullptr);
        d.present(REAL_CLI);
        QVERIFY(browser.reveal(chapter + "clean.txt"));
        auto tree = d.findChild<QTreeWidget *>("reviewTree");
        auto list = d.findChild<QTreeWidget *>("reviewFindings");
        auto coverage = d.findChild<QLabel *>("reviewCoverage");
        QTRY_COMPARE(list->topLevelItemCount(), 1);
        QVERIFY(d.findChild<QLabel *>("reviewSummary")->text().contains("75.0% (3/4)"));
        QVERIFY(coverage->text().contains("25.0% (1/4)"));
        auto count = [tree](const QString &status) {
            return tree->findItems(status, Qt::MatchRecursive | Qt::MatchExactly, 1).size();
        };
        QCOMPARE(count("Missing"), 1);
        QCOMPARE(count("Clean"), 1);
        QCOMPARE(count("1 open · Partial"), 1);
        click(list, 0);
        QCOMPARE(preview.source->filename(), first);
        QCOMPARE(preview.source->textCursor().selectedText(), "the the");
        d.findChild<QPushButton *>("correct")->click();
        QTRY_COMPARE(list->topLevelItem(0)->text(3), "Correct finding");
        QCOMPARE(count("Partial"), 1);
        QVERIFY(coverage->text().contains("25.0% (1/4)"));
    }
    void legacyAndLargeReport() {
        Settings settings;
        settings.scheme = Scheme::Light;
        settings.theme().apply();
        auto r = data;
        r.remove("project_id");
        auto s = r["scenes"].toArray().at(0).toObject();
        auto hit = s["findings"].toArray().at(0);
        QJsonArray rows;
        for (int i = 0; i < 1500; ++i)
            rows.append(hit);
        s["findings"] = rows;
        r["scenes"] = QJsonArray{s};
        QFile::remove(QFileInfo(report).dir().filePath("review.json"));
        put(report, QJsonDocument(r).toJson());
        Preview preview;
        Browser browser(book, &preview);
        ReviewDialog d(browser, nullptr);
        d.present(REAL_CLI);
        auto list = d.findChild<QTreeWidget *>("reviewFindings");
        auto runs = d.findChild<QComboBox *>("reviewRuns");
        QTRY_COMPARE(runs->count(), 1);
        QCOMPARE(list->topLevelItemCount(), 0);
        QPushButton *link = nullptr;
        for (auto button : d.findChildren<QPushButton *>())
            if (button->text() == "Link to project…")
                link = button;
        QVERIFY(link && link->isVisible());
        confirm("Link run");
        link->click();
        QTRY_COMPARE(list->topLevelItemCount(), 1500);
        click(list, 731);
        d.findChild<QPushButton *>("intentional")->click();
        QTRY_COMPARE(list->topLevelItem(731)->text(3), "Intentional");
        QCOMPARE(list->topLevelItemCount(), 1500);
        QCOMPARE(list->currentItem(), list->topLevelItem(732));
        QCOMPARE(list->currentItem()->text(3), "Open");
        QVERIFY(list->viewport()->rect().intersects(list->visualItemRect(list->currentItem())));
        click(list, 730);
        d.findChild<QPushButton *>("false-positive")->click();
        QTRY_COMPARE(list->topLevelItem(730)->text(3), "False positive");
        QCOMPARE(list->currentItem(), list->topLevelItem(732));
        auto correct = d.findChild<QPushButton *>("correct");
        correct->click();
        QTRY_COMPARE(list->topLevelItem(732)->text(3), "Correct finding");
        correct->click();
        QTRY_COMPARE(list->topLevelItem(733)->text(3), "Correct finding");
        auto filter = d.findChild<QCheckBox *>("correctOnly");
        filter->click();
        QCOMPARE(list->topLevelItemCount(), 2);
        click(list, 0);
        d.findChild<QPushButton *>("resolveFinding")->click();
        QTRY_COMPARE(list->topLevelItemCount(), 1);
        QCOMPARE(list->currentItem(), list->topLevelItem(0));
        filter->click();
        QCOMPARE(list->topLevelItemCount(), 1500);
        QCOMPARE(list->topLevelItem(732)->text(3), "Correct · resolved");
        QCOMPARE(list->topLevelItem(733)->text(3), "Correct finding");
        auto tree = d.findChild<QTreeWidget *>("reviewTree");
        const auto clean = tree->findItems("clean.txt", Qt::MatchRecursive | Qt::MatchExactly);
        QVERIFY(!clean.isEmpty());
        QCOMPARE(clean.first()->background(0).color(), QColor("#e4e6ea"));
        tree->setCurrentItem(clean.first());
        QCOMPARE(list->topLevelItemCount(), 0);
        tree->setCurrentItem(tree->topLevelItem(0));
        QCOMPARE(list->topLevelItemCount(), 1500);
    }
    void incompatibleCli() {
        Preview preview;
        Browser browser(book, &preview);
        ReviewDialog d(browser, nullptr);
        d.present("/bin/false");
        auto notice = d.findChild<QLabel *>("reviewNotice");
        QTRY_VERIFY(notice->text().contains("CLI"));
        QVERIFY(!d.findChild<QPushButton *>("deleteRun")->isEnabled());
    }
};
int main(int argc, char **argv) {
    QTemporaryDir config;
    if (!config.isValid())
        return 2;
    qputenv("XDG_CONFIG_HOME", config.path().toUtf8());
    QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    QApplication app(argc, argv);
    app.setOrganizationName("rustaaja");
    app.setApplicationName("rustaaja");
    ReviewTest suite;
    return QTest::qExec(&suite, argc, argv);
}
#include "review.moc"
