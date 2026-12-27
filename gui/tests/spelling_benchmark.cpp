// Manual comparison target. Keep the editor workload identical for both revisions.
#include "app/rawedit.h"
#include <QApplication>
#include <QMimeData>
#include <QScrollBar>
#include <QtTest>
#include <sys/resource.h>

using namespace rustaaja;
namespace {
class Editor : public RawEdit {
  public:
    QElapsedTimer clock;
    qint64 elapsed = 0;
    bool viewportEvent(QEvent *event) override {
        const bool result = RawEdit::viewportEvent(event);
        if (event->type() == QEvent::Paint && !elapsed && clock.isValid())
            elapsed = clock.nsecsElapsed();
        return result;
    }
    template <class Action> double measure(Action action) {
        QApplication::processEvents();
        elapsed = 0;
        clock.start();
        action();
        while (!elapsed && clock.elapsed() < 2000)
            QApplication::processEvents();
        if (!elapsed)
            qFatal("No editor paint");
        return elapsed / 1e6;
    }
};
void report(const char *label, QList<double> samples) {
    std::sort(samples.begin(), samples.end());
    qInfo() << label << "n" << samples.size() << "median ms" << samples[(samples.size() - 1) / 2]
            << "p95 ms" << samples[(samples.size() * 95 - 1) / 100];
}
long peak() {
    rusage data{};
    getrusage(RUSAGE_SELF, &data);
    return data.ru_maxrss;
}
} // namespace

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    QTemporaryDir root;
    if (!root.isValid())
        return 1;
    ProjectFiles files(root.path());
    Documents docs(files);
    docs.registry = Registry::read("[tags.emphasis]\nkind='inline'\n");
    const auto scene = QByteArray("word book read write hello world "
                                  "[emphasis]zzqxx[/emphasis] café text don't ")
                           .repeated(3) +
                       "\n\n";
    const QString a = "manuscript/p/c/a.txt", b = "manuscript/p/c/b.txt";
    const auto bytes = scene.repeated(500);
    docs.load(a, Source{bytes}, true);
    docs.load(b, Source{bytes}, true);
    Editor editor;
    editor.resize(900, 600);
    editor.setFont(QFont("DejaVu Serif", 14));
    editor.show();
    if (!QTest::qWaitForWindowExposed(&editor))
        return 2;
    const auto before = peak();
    editor.bind(&docs, a, false);
    if (!editor.isFormatted())
        return 3;
    QTest::qWait(500);
    const auto loaded = peak();
    const bool live = !editor.extraSelections().isEmpty();
    qInfo() << "Live spelling" << live << "initial marks" << editor.extraSelections().size();
    QList<double> keys, highlights, scrolls, switches, pastes;
    for (int burst = 0; burst < 10; ++burst) {
        for (auto key : QByteArray("word word word zzqxy ")) {
            keys << editor.measure([&] { QTest::keyClicks(&editor, QString(QChar(key))); });
            QTest::qWait(10);
        }
        const int end = editor.textCursor().position() - 1;
        if (live) {
            auto marked = [&] {
                for (const auto &mark : editor.extraSelections())
                    if (mark.cursor.selectionEnd() == end && mark.cursor.selectedText() == "zzqxy")
                        return true;
                return false;
            };
            while (!marked() && editor.clock.elapsed() < 2000)
                QTest::qWait(1);
            if (!marked())
                return 4;
            highlights << editor.clock.nsecsElapsed() / 1e6;
        }
        QTest::qWait(qMax(0, 250 - int(editor.clock.elapsed())));
    }
    auto bar = editor.verticalScrollBar();
    for (int i = 1; i <= 50; ++i)
        scrolls << editor.measure([&] { bar->setValue(bar->maximum() * i / 50); });
    for (int i = 0; i < 20; ++i)
        switches << editor.measure([&] { editor.bind(&docs, i % 2 ? a : b, false); });
    QMimeData data;
    data.setText(QString("word ").repeated(2000));
    for (int i = 0; i < 5; ++i) {
        pastes << editor.measure([&] {
            if (!editor.pasteData(data))
                qFatal("Paste failed");
        });
        editor.history(false);
    }
    QTest::qWait(500);
    report("Key", keys);
    if (live)
        report("Highlight", highlights);
    report("Scroll", scrolls);
    report("Switch", switches);
    report("Paste", pastes);
    qInfo() << "Peak KiB before/loaded/final" << before << loaded << peak();
}
