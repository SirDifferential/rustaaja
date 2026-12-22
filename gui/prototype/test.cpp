#include "editor.h"
#include <QAccessible>
#include <QClipboard>
#include <QPlainTextEdit>
#include <QSaveFile>
#include <QScrollBar>
#include <QTextBlock>
#include <QtTest>
#include <sys/resource.h>
using namespace probe;

static void layoutNow(QTextEdit &w) {
    w.document()->documentLayout()->documentSize();
    w.viewport()->repaint();
    QCoreApplication::processEvents();
}
static double ms(QElapsedTimer &clock) { return clock.nsecsElapsed() / 1e6; }
static long peakKiB() {
    rusage r{};
    getrusage(RUSAGE_SELF, &r);
    return r.ru_maxrss;
}
static QByteArray savedText(QTextEdit &e) {
    return e.document()->toRawText().replace(QChar::ParagraphSeparator, '\n').toUtf8();
}

class Probe : public QObject {
    Q_OBJECT
  private slots:
    void initTestCase() {
        qInfo() << "Platform" << QGuiApplication::platformName() << "Qt" << qVersion() << "DPR"
                << qApp->devicePixelRatio();
    }
    void fidelity() {
        QByteArray original = QByteArray(sample).replace("\n", "\r\n");
        Buffer b(original);
        Editor e;
        QVERIFY2(e.attach(b), qPrintable(e.message));
        QVERIFY(!e.view().text.contains("[emphasis]"));
        QVERIFY(e.view().text.contains("[literal]"));
        QCOMPARE(e.view().text.count(QChar::ObjectReplacementCharacter), 2);
        QCOMPARE(savedText(e), e.view().text.toUtf8());
        int p = e.view().text.indexOf("green");
        e.select(p, p + 1);
        auto fmt = e.textCursor().charFormat();
        QCOMPARE(fmt.toolTip(), QString("epigraph › emphasis › strong"));
        QVERIFY(fmt.underlineStyle() != QTextCharFormat::NoUnderline);
        QVERIFY(!fmt.fontItalic() && !fmt.font().bold());
        QVERIFY(fmt.background().color() != QColor(Qt::black));
        QCOMPARE(e.view().position(original.indexOf("[epigraph]")), 0);
        e.jump(2);
        QCOMPARE(e.textCursor().position(), 0);
        QVERIFY(e.attach(b, true));
        QVERIFY(e.view().text.contains("[strong]"));
        QVERIFY(e.attach(b));
        QCOMPARE(b.source, original);
        QVERIFY(!b.dirty());
        QVERIFY(b.undo.isEmpty());
        QVERIFY(QAccessible::queryAccessibleInterface(&e)->textInterface());
        int marker = e.view().text.indexOf(QChar::ObjectReplacementCharacter);
        e.select(marker, marker + 1);
        QVERIFY(!e.replace("changed"));
        QTest::keyClick(&e, Qt::Key_Delete);
        QVERIFY(!b.source.contains("[image"));
        e.history();
        QCOMPARE(b.source, original);
    }
    void invalid() {
        Projection m;
        for (QByteArray s :
             {"[unknown]a[/unknown]", "[emphasis]x", "[strong][/strong]",
              "[emphasis]x\n\ny[/emphasis]", "[image src=\"../unsafe\" /]",
              "[image src=\"assets/images/x.png\" layout=\"fullpage\" /]",
              "[strong][emphasis]x[/strong][/emphasis]", "\\q", "[epigraph]\n[/epigraph]"}) {
            QVERIFY2(!m.parse(s), s.constData());
            QVERIFY(m.parse(s, true));
        }
        QVERIFY(!m.parse(QByteArray::fromHex("c080"), true));
        QVERIFY(m.parse(QString("[strong]\ufeffhi[/strong]").toUtf8()));
        QCOMPARE(m.text, QStringLiteral("\ufeffhi"));
        Buffer b("text");
        Editor e;
        QVERIFY(e.attach(b, true));
        e.select(0, 0);
        QVERIFY(e.replace("[unknown]"));
        QVERIFY(!e.attach(b));
        QVERIFY(e.raw());
        QCOMPARE(b.source, QByteArray("[unknown]text"));
        e.history();
        QVERIFY(e.attach(b));
    }
    void literalAndOffsets() {
        Buffer b("é🌊é\r\nhello world");
        Editor e;
        QVERIFY(e.attach(b));
        QCOMPARE(e.view().position(6), 3);
        QCOMPARE(e.view().position(7), 3);
        QCOMPARE(e.view().offset(6), 11);
        QVERIFY(!e.view().boundary(2));
        QVERIFY(!e.view().boundary(4));
        e.select(2, 2);
        QVERIFY(!e.replace("bad"));
        e.select(6, 17);
        QVERIFY(e.replace("[emphasis]hello world\\--"));
        QCOMPARE(b.source, QByteArray("é🌊é\r\n\\[emphasis\\]hello world\\\\--"));
        QCOMPARE(e.view().text, QString("é🌊é\n[emphasis]hello world\\--"));
        e.history();
        QVERIFY(!b.dirty());
        e.select(5, 5);
        QTest::keyClick(&e, Qt::Key_Backspace);
        QCOMPARE(b.source, QByteArray("é🌊\r\nhello world"));
        QTest::keyClick(&e, Qt::Key_Backspace);
        QCOMPARE(b.source, QByteArray("é\r\nhello world"));
    }
    void styles() {
        Buffer b("A[emphasis]bc[/emphasis][strong]de[/strong]F");
        Editor e;
        QVERIFY(e.attach(b));
        e.select(1, 1);
        QTest::keyClicks(&e, "x");
        QCOMPARE(b.source, QByteArray("Ax[emphasis]bc[/emphasis][strong]de[/strong]F"));
        e.history();
        e.select(2, 2);
        QTest::keyClicks(&e, "x");
        QCOMPARE(b.source, QByteArray("A[emphasis]bxc[/emphasis][strong]de[/strong]F"));
        e.history();
        e.select(0, 5);
        QVERIFY(e.toggle("emphasis"));
        QCOMPARE(b.source, QByteArray("[emphasis]Abc[strong]de[/strong][/emphasis]F"));
        e.select(1, 4);
        QVERIFY(e.toggle("emphasis"));
        QCOMPARE(e.view().text, QString("AbcdeF"));
        QVERIFY(!e.view().cells[3].tags.contains("emphasis"));
        QVERIFY(e.view().cells[3].tags.contains("strong"));
        QVERIFY(e.view().cells[4].tags.contains("emphasis"));
        e.history();
        e.history();
        QVERIFY(!b.dirty());
        e.select(2, 4);
        QVERIFY(e.replace(""));
        QCOMPARE(b.source, QByteArray("A[emphasis]b[/emphasis][strong]e[/strong]F"));
        e.select(1, 2);
        QVERIFY(e.replace(""));
        QVERIFY(!b.source.contains("emphasis"));
        e.select(0, 0);
        QVERIFY(e.toggle("strong"));
        QVERIFY(e.replace("next"));
        QVERIFY(b.source.startsWith("[strong]next[/strong]"));
    }
    void paragraphs() {
        Buffer b("Two lines\nnext\n\nLast");
        Editor e;
        QVERIFY(e.attach(b));
        e.select(1, 3);
        QVERIFY(e.blockStyle());
        QCOMPARE(b.source, QByteArray("[epigraph]\nTwo lines\nnext\n[/epigraph]\n\nLast"));
        e.history();
        e.select(3, 4);
        QVERIFY(!e.toggle("strong"));
        QVERIFY(!b.dirty());
        e.select(0, e.view().text.size());
        QVERIFY(e.toggle("strong"));
        QVERIFY(b.source.contains("[/strong]\n\n[strong]"));
        e.history();
        e.select(0, 3);
        QVERIFY(e.toggle("emphasis"));
        e.select(1, 1);
        QTest::keyClick(&e, Qt::Key_Return);
        QVERIFY(b.source.startsWith("[emphasis]T\nwo[/emphasis]"));
        QTest::keyClick(&e, Qt::Key_Return);
        QVERIFY2(b.source.startsWith("[emphasis]T[/emphasis]\n\n[emphasis]wo[/emphasis]"),
                 b.source.constData());
    }
    void clipboard() {
        Buffer b("[emphasis]light[/emphasis]");
        Editor e;
        QVERIFY(e.attach(b));
        e.select(1, 4);
        QScopedPointer<QMimeData> clip(e.createMimeDataFromSelection());
        QCOMPARE(clip->text(), QString("igh"));
        e.select(5, 5);
        QVERIFY(e.pasteData(*clip));
        QVERIFY(b.source.endsWith("[emphasis]igh[/emphasis]"));
        e.history();
        e.select(1, 4);
        QTest::keyClick(&e, Qt::Key_X, Qt::ControlModifier);
        if (e.message.contains("Clipboard unavailable")) {
            QCOMPARE(QGuiApplication::platformName(), QString("wayland"));
            QVERIFY(!b.dirty());
        } else {
            QCOMPARE(e.view().text, QString("lt"));
            e.history();
            QVERIFY(!b.dirty());
        }
        QMimeData external;
        external.setHtml("<i>styled</i>");
        external.setText("[strong]");
        e.select(5, 5);
        QVERIFY(e.pasteData(external));
        QVERIFY(b.source.endsWith("\\[strong\\]"));
        external.setData("application/x-rustaaja-semantic+json", R"({"v":1,"source":"[unknown]"})");
        QVERIFY(e.pasteData(external));
        QVERIFY(e.message.contains("Invalid semantic"));
        QVERIFY(!b.source.contains("unknown"));
    }
    void nativeInput() {
        Buffer b("Word");
        Editor e;
        QVERIFY(e.attach(b));
        e.select(4, 4);
        QTest::keyClick(&e, Qt::Key_B, Qt::ControlModifier);
        QTest::keyClick(&e, Qt::Key_I, Qt::ControlModifier);
        QKeyEvent dead(QEvent::KeyPress, Qt::Key_Dead_Acute, Qt::NoModifier);
        QApplication::sendEvent(&e, &dead);
        QVERIFY(!b.dirty());
        QKeyEvent composed(QEvent::KeyPress, Qt::Key_E, Qt::NoModifier, "é");
        QApplication::sendEvent(&e, &composed);
        QCOMPARE(b.source, QByteArray("Wordé"));
        QVERIFY(!e.fontItalic());
        QTest::keyClick(&e, Qt::Key_Z, Qt::ControlModifier);
        QVERIFY(!b.dirty());
        QTest::keyClick(&e, Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier);
        QCOMPARE(b.source, QByteArray("Wordé"));
        QInputMethodEvent substitute;
        substitute.setCommitString("語", -1, 1);
        QApplication::sendEvent(&e, &substitute);
        QCOMPARE(b.source, QByteArray("Word語"));
    }
    void composition() {
        Buffer b("A");
        Editor e;
        QVERIFY(e.attach(b));
        e.select(1, 1);
        e.show();
        e.setFocus();
        QInputMethodEvent pre("kana", {});
        QApplication::sendEvent(&e, &pre);
        QCOMPARE(b.source, QByteArray("A"));
        QInputMethodEvent commit;
        commit.setCommitString("仮名[🌊]");
        QApplication::sendEvent(&e, &commit);
        QCoreApplication::processEvents();
        QCOMPARE(b.source, QByteArray("A仮名\\[🌊\\]"));
        QCOMPARE(savedText(e), e.view().text.toUtf8());
        e.history();
        QCOMPARE(b.source, QByteArray("A"));
    }
    void undo() {
        Buffer a(""), b("Second"), limited("", 2), tiny("", 10000, 1);
        Editor e;
        QVERIFY(e.attach(a));
        QTest::keyClicks(&e, "one");
        QCOMPARE(a.undo.size(), 1);
        QVERIFY(e.attach(b));
        QTest::keyClicks(&e, "two");
        QVERIFY(e.attach(a));
        e.history();
        QVERIFY(!a.dirty());
        QVERIFY(b.dirty());
        e.history(true);
        QCOMPARE(a.source, QByteArray("one"));
        QVERIFY(e.attach(limited));
        for (int i = 0; i < 3; ++i)
            QVERIFY(e.replace("a"));
        QCOMPARE(limited.undo.size(), 2);
        e.history();
        e.history();
        e.history();
        QCOMPARE(limited.source, QByteArray("a"));
        QVERIFY(e.attach(tiny));
        QVERIFY(e.replace("abc"));
        QVERIFY(tiny.undo.isEmpty());
        ++tiny.revision;
        QVERIFY(!e.replace("stale"));
    }
    void navigation() {
        QByteArray line = QByteArray("green ferry over the bay ").repeated(20);
        Buffer b(line + "\nTrue line\n\nAfter");
        Editor e;
        e.setFixedSize(350, 210);
        QVERIFY(e.attach(b));
        e.show();
        layoutNow(e);
        auto first = e.document()->firstBlock();
        int lines = first.layout()->lineCount();
        QVERIFY(lines > 2);
        e.select(3, 3);
        int x = e.cursorRect().x();
        QTest::keyClick(&e, Qt::Key_Down);
        QVERIFY(e.textCursor().position() > 3);
        QCOMPARE(e.textCursor().blockNumber(), 0);
        QTest::keyClick(&e, Qt::Key_Up);
        QVERIFY(qAbs(e.cursorRect().x() - x) < 3);
        QTest::keyClick(&e, Qt::Key_End);
        QVERIFY(e.textCursor().position() < line.size());
        QTest::keyClick(&e, Qt::Key_Home);
        QCOMPARE(e.textCursor().position(), 0);
        QTest::keyClick(&e, Qt::Key_Down, Qt::ControlModifier | Qt::ShiftModifier);
        QCOMPARE(e.textCursor().selectionEnd(), line.size() + 1);
        QTest::keyClick(&e, Qt::Key_Up, Qt::ControlModifier);
        QCOMPARE(e.textCursor().position(), 0);
        QTest::keyClick(&e, Qt::Key_Right, Qt::ControlModifier);
        QCOMPARE(e.textCursor().position(), 6);
        QTest::keyClick(&e, Qt::Key_Left, Qt::ControlModifier);
        QCOMPARE(e.textCursor().position(), 0);
        QTest::keyClick(&e, Qt::Key_Right, Qt::ControlModifier | Qt::ShiftModifier);
        QVERIFY(e.textCursor().selectedText().contains("green"));
        e.select(0, 0);
        QTest::keyClick(&e, Qt::Key_PageDown);
        QVERIFY(e.textCursor().position() > 0);
        auto page = e.textCursor().position();
        QTest::keyClick(&e, Qt::Key_PageUp);
        QVERIFY(e.textCursor().position() < page);
        e.select(0, 0);
        QTest::keyClick(&e, Qt::Key_Delete, Qt::ControlModifier);
        QVERIFY(b.source.startsWith("ferry"));
        e.history();
        e.setFixedSize(610, 210);
        layoutNow(e);
        QVERIFY(e.document()->firstBlock().layout()->lineCount() < lines);
        QVERIFY(!b.dirty());
    }
    void editMatrix() {
        const QByteArray raw =
            "A[strong]x[emphasis]yz[/emphasis][emphasis]é[/emphasis]q[/strong]\\[é🌊";
        Buffer b(raw);
        Editor e;
        QVERIFY(e.attach(b));
        const QString visible = e.view().text;
        for (int a = 0; a <= visible.size(); ++a) {
            if (!e.view().boundary(a))
                continue;
            for (int end = a; end <= visible.size(); ++end) {
                if (!e.view().boundary(end))
                    continue;
                e.select(a, end);
                QVERIFY2(e.replace("[", true), qPrintable(e.message));
                QString expected = visible.left(a) + "[" + visible.mid(end);
                QCOMPARE(e.view().text, expected);
                Projection fresh;
                QVERIFY2(fresh.parse(b.source), qPrintable(fresh.error));
                QCOMPARE(fresh.text, expected);
                for (int p = 0; p < fresh.cells.size(); ++p) {
                    QCOMPARE(fresh.cells[p].tags, e.view().cells[p].tags);
                    QCOMPARE(fresh.cells[p].lo, e.view().cells[p].lo);
                }
                e.history();
                QCOMPARE(b.source, raw);
                if (a == end)
                    continue;
                e.select(a, end);
                QVERIFY2(e.toggle("emphasis"), qPrintable(e.message));
                QCOMPARE(e.view().text, visible);
                e.history();
                QCOMPARE(b.source, raw);
            }
        }
    }
    void cliRoundTrip() {
        QTemporaryDir tmp(QDir::currentPath() + "/probe-cli-XXXXXX");
        QVERIFY(tmp.isValid());
        QProcess cli;
        cli.setWorkingDirectory(tmp.path());
        cli.setProgram(QString(PROBE_CLI));
        auto run = [&](QStringList args) {
            cli.setArguments(QStringList{"--format", "ndjson"} + args);
            cli.start();
            if (!cli.waitForFinished(10000) || cli.exitStatus() != QProcess::NormalExit)
                return -1;
            if (cli.exitCode() != 0)
                qWarning() << cli.readAllStandardOutput();
            return cli.exitCode();
        };
        QCOMPARE(run({"init", "."}), 0);
        QVERIFY(QFile::copy(QString(EXAMPLE_DIR) + "/../example-novel/assets/images/lantern.png",
                            tmp.filePath("assets/images/bay.png")));
        Buffer b(sample);
        Editor e;
        QVERIFY(e.attach(b));
        int p = e.view().text.indexOf("gull");
        e.select(p, p + 4);
        QVERIFY(e.toggle("strong"));
        e.select(p + 2, p + 2);
        QVERIFY(e.replace("[emphasis]"));
        e.select(p + 1, p + 1);
        QTest::keyClick(&e, Qt::Key_Return);
        QTest::keyClick(&e, Qt::Key_Return);
        QSaveFile file(tmp.filePath("manuscript/part-one/chapter-one/scene-one.txt"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(b.source), b.source.size());
        QVERIFY(file.commit());
        QCOMPARE(run({"validate", "--strict"}), 0);
        QFile read(file.fileName());
        QVERIFY(read.open(QIODevice::ReadOnly));
        QCOMPARE(read.readAll(), b.source);
    }
    void budget() {
        Buffer b("", 10000);
        for (int i = 0; i < 10001; ++i)
            b.record({i, i, i + 1, {}, "x"}, false);
        QCOMPARE(b.undo.size(), 10000);
        QCOMPARE(b.undo.first().at, 1);
        qInfo() << "10000 one-byte deltas estimated bytes" << b.bytes;
        Buffer bounded("", 10000, 3 * (sizeof(Buffer::Change) + 1));
        for (int i = 0; i < 9; ++i)
            bounded.record({i, i, i + 1, {}, "x"}, false);
        QCOMPARE(bounded.undo.size(), 3);
        QCOMPARE(bounded.undo.first().at, 6);
    }
    void compareWidgets() {
        const QString words = QString("On the stone quay the watch went by at noon. ").repeated(60);
        auto measure = [&](auto &w, Qt::Alignment alignment) {
            w.setFont(QFont("DejaVu Serif", 14));
            w.setFixedSize(450, 280);
            w.setPlainText(words);
            QTextCursor all(w.document());
            all.select(QTextCursor::Document);
            QTextBlockFormat fmt;
            fmt.setAlignment(alignment);
            all.setBlockFormat(fmt);
            w.show();
            QCoreApplication::processEvents();
            w.viewport()->repaint();
            auto layout = w.document()->firstBlock().layout();
            double shortest = 1e6, longest = 0;
            for (int i = 0; i < layout->lineCount() - 1; ++i) {
                auto line = layout->lineAt(i);
                int end = line.textStart() + line.textLength();
                while (end > line.textStart() && words[end - 1].isSpace())
                    --end;
                double edge = line.cursorToX(end);
                shortest = qMin(shortest, edge);
                longest = qMax(longest, edge);
            }
            qInfo() << w.metaObject()->className() << alignment << "lines" << layout->lineCount()
                    << "ink edge range" << shortest << longest;
            return longest - shortest;
        };
        QTextEdit rich;
        QPlainTextEdit plain;
        auto ragged = measure(rich, Qt::AlignLeft);
        auto justified = measure(rich, Qt::AlignJustify);
        measure(plain, Qt::AlignLeft);
        measure(plain, Qt::AlignJustify);
        QVERIFY(ragged > 5);
        QVERIFY(justified < 2);
        Buffer b(words.toUtf8());
        Editor e;
        e.resize(450, 280);
        QVERIFY(e.attach(b));
        e.justify(true);
        e.show();
        layoutNow(e);
        QVERIFY(e.document()->firstBlock().blockFormat().alignment() & Qt::AlignJustify);
        QVERIFY(!b.dirty());
    }
    void publishedExample() {
        int count = 0, bytes = 0, maximum = 0;
        double elapsed = 0, slowest = 0;
        // Only exercise registered, active files of the licensed example.
        QProcess tree;
        tree.setWorkingDirectory(QString(EXAMPLE_DIR));
        tree.start(QString(PROBE_CLI), {"--format", "ndjson", "tree"});
        QVERIFY(tree.waitForFinished(10000));
        QCOMPARE(tree.exitStatus(), QProcess::NormalExit);
        QCOMPARE(tree.exitCode(), 0);
        const auto lines = tree.readAllStandardOutput().split('\n');
        for (const auto &line : lines) {
            const auto node = QJsonDocument::fromJson(line).object();
            if (node["event"] != "tree_node" || node["kind"] != "scene" ||
                !node["effective_enabled"].toBool())
                continue;
            const QString path = node["path"].toString();
            QVERIFY(path.startsWith("manuscript/") || path.startsWith("backmatter/"));
            QCOMPARE(QDir::cleanPath(path), path);
            QFile file(QDir(QString(EXAMPLE_DIR)).filePath(path));
            QVERIFY(file.open(QIODevice::ReadOnly));
            QByteArray source = file.readAll();
            Buffer b(source);
            Editor e;
            e.resize(740, 540);
            QElapsedTimer clock;
            clock.start();
            QVERIFY2(e.attach(b), qPrintable(e.message));
            e.document()->documentLayout()->documentSize();
            auto duration = ms(clock);
            elapsed += duration;
            slowest = qMax(slowest, duration);
            QVERIFY(savedText(e) == e.view().text.toUtf8());
            QVERIFY(e.attach(b, true));
            QVERIFY(e.attach(b));
            QVERIFY(b.source == source);
            maximum = qMax(maximum, int(source.size()));
            bytes += source.size();
            ++count;
        }
        qInfo() << "Example scenes" << count << "bytes" << bytes << "largest" << maximum
                << "projection and layout ms total/max" << elapsed << slowest;
        QCOMPARE(count, 60);
    }
    void scale() {
        // Thirty words per paragraph, one synthetic scene held for this test.
        QByteArray para = "Along the [emphasis]quiet shore[/emphasis] a bell rang and the wind "
                          "turned. We waited by the water until the last of the fishing boats made "
                          "it safely back into the harbor.\n\n";
        QByteArray input = para.repeated(500);
        Buffer b(input);
        Editor e;
        e.resize(760, 560);
        e.show();
        layoutNow(e);
        long initial = peakKiB();
        QElapsedTimer clock;
        clock.start();
        QVERIFY(e.attach(b));
        layoutNow(e);
        double load = ms(clock);
        e.select(4, 4);
        QList<double> times;
        for (int n = 0; n < 40; ++n) {
            clock.restart();
            QTest::keyClick(&e, Qt::Key_X);
            layoutNow(e);
            times.append(ms(clock));
        }
        std::sort(times.begin(), times.end());
        QVERIFY(b.source.startsWith("Alonxxxx"));
        QCOMPARE(b.undo.size(), 1);
        auto cost = b.bytes;
        clock.restart();
        e.history();
        layoutNow(e);
        auto undo = ms(clock);
        QVERIFY(!b.dirty());
        clock.restart();
        e.justify(true);
        layoutNow(e);
        double justify = ms(clock);
        clock.restart();
        auto hits = e.view().text.count("harbor");
        double search = ms(clock);
        QCOMPARE(hits, 500);
        QTemporaryDir tmp(QDir::currentPath() + "/probe-save-XXXXXX");
        QVERIFY(tmp.isValid());
        QList<double> saves;
        for (int n = 0; n < 9; ++n) {
            clock.restart();
            QSaveFile out(tmp.filePath("sample.txt"));
            QVERIFY(out.open(QIODevice::WriteOnly));
            QCOMPARE(out.write(b.source), b.source.size());
            QVERIFY(out.commit());
            saves.append(ms(clock));
        }
        std::sort(saves.begin(), saves.end());
        qInfo() << "bytes raw/UTF16/cell array/undo group" << b.source.size()
                << e.view().text.size() * 2 << e.view().cells.capacity() * sizeof(Cell) << cost
                << "peak RSS KiB before/after" << initial << peakKiB();
        qInfo() << "ms load, key median/p95, undo, justify, count, save median/max" << load
                << times[20] << times[37] << undo << justify << search << saves[4] << saves.last();
    }
};
QTEST_MAIN(Probe)
#include "test.moc"
