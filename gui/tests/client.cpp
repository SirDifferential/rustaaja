#include "cli/client.h"
#include "cli/processgroup.h"
#include "cli/stream.h"
#include <QtTest>
#include <cerrno>
#include <csignal>
#include <toml++/toml.hpp>
#include <unistd.h>

using namespace rustaaja;
namespace {
void writeFile(const QString &path, const QByteArray &bytes) {
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    QCOMPARE(file.write(bytes), bytes.size());
}
QByteArray readFile(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray{};
}
Result run(CliClient &client, Request request) {
    QSignalSpy spy(&client, &CliClient::finished);
    if (!client.start(request) || !spy.wait(15000)) {
        QTest::qFail("Job busy or timed out", __FILE__, __LINE__);
        return {};
    }
    return spy.first().first().value<Result>();
}
} // namespace
class ClientTest : public QObject {
    Q_OBJECT
  private slots:
    void sessionAfterExit() {
        ProcessGroup group;
        QProcess child;
        QVERIFY(group.prepare(child));
        child.start("/bin/true", {});
        QVERIFY(child.waitForStarted());
        auto pid = child.processId();
        QVERIFY(child.waitForFinished());
        QCOMPARE(child.exitCode(), 0);
        QCOMPARE(group.confirm(pid), QString());
        // Final pipe data can request a stop before the job handles finished().
        QVERIFY(group.signal(SIGTERM, false));
        QCOMPARE(group.descendants(), ProcessGroup::Empty);
    }
    void deniedSession() {
        ProcessGroup group;
        QProcess child;
        QVERIFY(group.prepare(child));
        auto setup = child.childProcessModifier();
        child.setChildProcessModifier([setup] {
            // A process group leader cannot create a new session.
            if (::setpgid(0, 0) != 0)
                ::_exit(124);
            setup();
        });
        child.start("/bin/true", {});
        QVERIFY(child.waitForStarted());
        auto pid = child.processId();
        QVERIFY(child.waitForFinished());
        QCOMPARE(child.exitCode(), 125);
        QCOMPARE(group.confirm(pid), "Cannot create compiler session: " + qt_error_string(EPERM));
        QVERIFY(!group.signal(SIGTERM, true));
    }
    void missingSession() {
        ProcessGroup group;
        QProcess child;
        QVERIFY(group.prepare(child));
        child.setChildProcessModifier([] {});
        child.start("/bin/true", {});
        QVERIFY(child.waitForStarted());
        auto pid = child.processId();
        QVERIFY(child.waitForFinished());
        QVERIFY(!group.confirm(pid).isEmpty());
        QVERIFY(!group.signal(SIGTERM, true));
    }
    void channels() {
        QTemporaryDir dir(QDir::tempPath() + "/book Ω ; XXXXXX");
        QVERIFY(dir.isValid());
        CliClient cli(FAKE_CLI);
        QSignalSpy phases(&cli, &CliClient::phaseStarted);
        Request request{
            dir.path(), {"validate", "--export-profile", "a b; $(echo hello)", "--strict"}, 42};
        writeFile(dir.filePath("scenario"), "split");
        auto result = run(cli, request);
        QVERIFY2(result.outcome == Outcome::Success, qPrintable(result.message));
        QCOMPARE(result.request.revision, 42);
        QCOMPARE(phases.count(), 2);
        QVERIFY(std::any_of(result.events.begin(), result.events.end(),
                            [](auto e) { return e["message"] == "é🌊"; }));
        QStringList args{"--format", "ndjson", "--project", QDir(dir.path()).canonicalPath()};
        QCOMPARE(QJsonDocument::fromJson(readFile(dir.filePath("arguments"))).array(),
                 QJsonArray::fromStringList(args + request.arguments));
        writeFile(dir.filePath("scenario"), "noise");
        auto noisy = run(cli, request);
        QCOMPARE(noisy.outcome, Outcome::Success);
        QVERIFY(noisy.logTruncated);
        QCOMPARE(noisy.standardError, QByteArray(65536, 'w'));
    }
    void invalid() {
        QTemporaryDir dir;
        CliClient cli(FAKE_CLI);
        Request request{dir.path(), {"validate"}};
        for (auto mode : {"empty", "version", "wrongCommand", "wrongProject", "truncated",
                          "sequence", "malformed", "invalidUtf8", "overflow", "secondStart",
                          "badSpan", "badPhase", "noTerminal", "counts", "terminalMismatch",
                          "doubleTerminal", "trailing", "wrongExit"}) {
            writeFile(dir.filePath("scenario"), mode);
            auto result = run(cli, request);
            QVERIFY2(result.outcome == Outcome::ProtocolError,
                     qPrintable(QString("%1 (exit %2): %3")
                                    .arg(mode)
                                    .arg(result.exitCode)
                                    .arg(result.message)));
            if (QByteArray(mode) == "overflow")
                QVERIFY(result.message.contains("1 MiB"));
            QVERIFY(!result.message.isEmpty());
            QVERIFY(result.events.isEmpty());
        }
        writeFile(dir.filePath("scenario"), "crash");
        QCOMPARE(run(cli, request).outcome, Outcome::Crashed);
        CliClient missing(dir.filePath("missing"));
        auto error = run(missing, request);
        QCOMPARE(error.outcome, Outcome::LaunchError);
        QVERIFY(error.message.contains("rustaaja-cli"));
    }
    void artifacts() {
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkdir("build"));
        const auto path = dir.filePath("build/odt.odt");
        const auto outside = dir.filePath("outside.odt");
        writeFile(outside, "existing");
        CliClient cli(FAKE_CLI);
        Request request{dir.path(), {"build", "odt"}};
        writeFile(dir.filePath("scenario"), "ok");
        QCOMPARE(run(cli, request).outcome, Outcome::ProtocolError);
        QVERIFY(QFile::link(outside, path));
        QCOMPARE(run(cli, request).outcome, Outcome::ProtocolError);
        QVERIFY(QFile::remove(path));
        QCOMPARE(::link(QFile::encodeName(outside), QFile::encodeName(path)), 0);
        QCOMPARE(run(cli, request).outcome, Outcome::ProtocolError);
        QVERIFY(QFile::remove(path));
        writeFile(path, "published");
        QCOMPARE(run(cli, request).artifacts.size(), 1);
        for (auto mode : {"escape", "absolute", "profile", "partial", "format", "missingArtifact",
                          "duplicate", "lateError", "crash", "wrongExit"}) {
            writeFile(dir.filePath("scenario"), mode);
            auto result = run(cli, request);
            QVERIFY2(result.outcome != Outcome::Success, mode);
            if (QByteArray(mode) == "lateError")
                QCOMPARE(result.outcome, Outcome::Rejected);
            QVERIFY(result.artifacts.isEmpty());
            for (auto event : result.events)
                QVERIFY(event["event"] != "artifact");
        }
        QCOMPARE(readFile(outside), "existing");
    }
    void cancellation() {
        QTemporaryDir dir;
        CliClient cli(FAKE_CLI);
        Request request{dir.path(), {"validate"}};
        QSignalSpy done(&cli, &CliClient::finished);
        auto id = cli.start(request);
        cli.cancel();
        QVERIFY(done.wait());
        QCOMPARE(done.takeFirst().first().value<Result>().outcome, Outcome::Cancelled);
        for (bool stale : {true, false}) {
            writeFile(dir.filePath("scenario"), stale ? "sleep" : "orphan");
            QCOMPARE(cli.start(request), ++id);
            QCOMPARE(cli.start(request), 0);
            const auto ready = dir.filePath("ready");
            QTRY_VERIFY_WITH_TIMEOUT(readFile(ready).toInt() > 1, 3000);
            const auto pid = readFile(ready).toInt();
            QVERIFY(::getpgid(pid) > 1 && ::getpgid(pid) != ::getpgrp());
            if (stale)
                cli.invalidate();
            else
                cli.cancel();
            QTRY_COMPARE_WITH_TIMEOUT(done.count(), 1, 5000);
            auto result = done.takeFirst().first().value<Result>();
            QCOMPARE(result.generation, id);
            QCOMPARE(result.outcome, stale ? Outcome::Stale : Outcome::Cancelled);
            QVERIFY(result.events.isEmpty());
            QVERIFY(::kill(pid, 0) == -1 && errno == ESRCH);
            QVERIFY(QFile::remove(ready));
        }
        writeFile(dir.filePath("scenario"), "ok");
        auto current = run(cli, request);
        QCOMPARE(current.outcome, Outcome::Success);
        QCOMPARE(current.generation, id + 1);
        QCOMPARE(done.size(), 1);
    }
    void lateInvalidation() {
        QTemporaryDir dir;
        writeFile(dir.filePath("scenario"), "ok");
        CliClient cli(FAKE_CLI);
        connect(&cli, &CliClient::phaseStarted, &cli, [&] { cli.invalidate(); });
        auto stale = run(cli, {dir.path(), {"validate"}});
        QCOMPARE(stale.outcome, Outcome::Stale);
        QVERIFY(stale.events.isEmpty());
    }
    void incompatibleTree() {
        auto tree = readFile(CAPTURES "/tree.ndjson");
        QVERIFY(tree.contains("\"effective_enabled\":true,"));
        tree.replace("\"effective_enabled\":true,", "");
        Result result;
        result.request = {".", {"tree"}};
        Stream stream(result);
        QVERIFY(!stream.feed(tree));
        stream.finish(0);
        QCOMPARE(result.outcome, Outcome::ProtocolError);
    }
    void captures() {
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkdir("build"));
        writeFile(dir.filePath("build/odt.odt"), "full");
        writeFile(dir.filePath("build/odt-partial-fa5242db032f3eeb.odt"), "partial");
        QMap<QString, QStringList> commands{
            {"full", {"build", "odt", "--export-profile", "odt", "--strict"}},
            {"partial",
             {"build", "odt", "--scene", "manuscript/part-one/chapter-one/café two.txt"}},
            {"stats", {"stats", "--by-scene"}},
            {"tree", {"tree"}},
            {"strict", {"validate", "--strict", "--export-profile", "odt"}}};
        for (auto i = commands.begin(); i != commands.end(); ++i) {
            Result result;
            result.request = {dir.path(), i.value()};
            Stream stream(result);
            auto data = readFile(QString(CAPTURES "/") + i.key() + ".ndjson");
            QVERIFY(!data.isEmpty());
            for (char byte : data)
                QVERIFY2(stream.feed(QByteArrayView(&byte, 1)), qPrintable(stream.error));
            bool rejected = i.key() == "strict";
            stream.finish(rejected ? 1 : 0);
            QVERIFY2(result.outcome == (rejected ? Outcome::Rejected : Outcome::Success),
                     qPrintable(result.message));
        }
    }
    void realCompiler() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        CliClient cli(REAL_CLI);
        auto root = dir.filePath("Book Ω");
        auto init = run(cli, {root, {"init"}});
        QVERIFY2(init.outcome == Outcome::Success, qPrintable(init.message + init.standardError));
        auto structure = toml::parse_file((root + "/structure.toml").toStdString());
        QCOMPARE(structure["parts"][0]["directory"].value_or(std::string{}),
                 std::string("part-one"));
        QString scene = "manuscript/part-one/chapter-one/scene-one.txt";
        writeFile(root + "/" + scene, "A short scene.\n");
        for (auto args : QList<QStringList>{{"tree"},
                                            {"stats", "--by-scene"},
                                            {"validate", "--strict"},
                                            {"build", "odt", "--scene", scene},
                                            {"clean"}}) {
            auto result = run(cli, {root, args});
            QVERIFY2(result.outcome == Outcome::Success,
                     qPrintable(args.join(' ') + ": " + result.message + result.standardError));
            if (args.first() == "build")
                QCOMPARE(result.artifacts.size(), 1);
        }
        writeFile(root + "/" + scene, QByteArray(1, char(0xff)));
        auto rejected = run(cli, {root, {"validate"}});
        QCOMPARE(rejected.outcome, Outcome::Rejected);
        QVERIFY(rejected.exitCode > 0);
        QVERIFY(!rejected.events.isEmpty());
    }
};
QTEST_GUILESS_MAIN(ClientTest)
#include "client.moc"
