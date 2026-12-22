// A real child process. Each test selects a scenario in its private working directory.
#include <QCoreApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QThread>
#include <csignal>
#include <cstdio>
#include <unistd.h>

namespace {
void send(const QByteArray &data, FILE *channel = stdout) {
    std::fwrite(data.constData(), 1, data.size(), channel);
    std::fflush(channel);
}
void ready(pid_t pid) {
    QFile marker("ready");
    if (!marker.open(QIODevice::WriteOnly))
        ::_exit(80);
    marker.write(QByteArray::number(pid));
}
} // namespace
int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    QFile config("scenario");
    if (!config.open(QIODevice::ReadOnly))
        return 89;
    const auto test = config.readAll();
    const auto args = app.arguments().mid(1);
    QFile record("arguments");
    if (!record.open(QIODevice::WriteOnly))
        return 88;
    record.write(QJsonDocument(QJsonArray::fromStringList(args)).toJson());
    record.close();
    if (test == "empty")
        return 0;
    if (test == "noise") {
        for (int i = 0; i < 200; ++i)
            send(QByteArray(4096, 'w'), stderr);
    }
    const bool build = args.contains("build");
    const QByteArray command = build ? "build" : "validate";
    int seq = 0;
    auto event = [&](QByteArray fields) {
        QByteArray line = "{\"command\":\"" + command + "\",\"seq\":" + QByteArray::number(++seq) +
                          ",\"v\":1," + fields + "}\r\n";
        if (test == "version")
            line.replace("\"v\":1", "\"v\":2");
        if (test == "wrongCommand")
            line.replace("validate", "tree");
        if (test == "wrongProject")
            line.replace("\"project\":\".\"", "\"project\":\"/other\"");
        if (test == "truncated" && line.contains("operation_finished"))
            line.chop(2);
        if (test == "split") {
            int cut = line.indexOf("🌊");
            if (cut >= 0) {
                send(line.left(cut + 1));
                QThread::msleep(25);
                send(line.mid(cut + 1));
                return;
            }
        }
        send(line);
    };
    event(QByteArray("\"event\":\"operation_started\",\"project\":\".\",\"target\":") +
          (build ? "\"odt\"" : "null"));
    if (test == "sequence")
        ++seq;
    if (test == "malformed")
        send("{nope}\n");
    if (test == "invalidUtf8")
        send(QByteArray("{\"a\":\"") + "\xff\"}\n");
    if (test == "overflow")
        send(QByteArray(1024 * 1024 + 1, 'x'));
    if (test == "secondStart")
        event(R"("event":"operation_started","project":".","target":null)");
    event(R"("event":"phase_started","phase":"parse")");
    if (test == "sleep" || test == "orphan") {
        if (test == "orphan") {
            auto child = ::fork();
            if (child < 0)
                return 88;
            if (child == 0) {
                std::signal(SIGTERM, SIG_IGN);
                ready(::getpid());
                ::sleep(12);
                ::_exit(0);
            }
        } else
            ready(::getpid());
        ::sleep(12);
    }
    if (test == "badSpan")
        event(
            R"("event":"diagnostic","severity":"warning","message":"x","file":"a.txt","code":"W0202","span":{"start_byte":2})");
    if (test == "badPhase")
        event(R"("event":"phase_finished","phase":"verify","success":true)");
    event(R"("event":"phase_finished","phase":"parse","success":true)");
    event(R"("event":"future_event","value":"ignorable")");
    if (!build) {
        event(R"("event":"phase_started","phase":"validate")");
        event(
            R"("event":"diagnostic","severity":"info","message":"é🌊","file":null,"span":null,"code":"I0101","extra":false)");
        event(R"("event":"phase_finished","phase":"validate","success":true)");
    } else {
        event(R"("event":"phase_started","phase":"publish")");
        event(R"("event":"phase_finished","phase":"publish","success":true)");
        QByteArray artifact =
            R"("event":"artifact","target":"odt","path":"build/odt.odt","partial":false,"export_profile":"odt")";
        if (test == "escape")
            artifact.replace("build/odt.odt", "build/../outside.odt");
        if (test == "absolute")
            artifact.replace("build/odt.odt", "/tmp/outside.odt");
        if (test == "profile")
            artifact.replace("\"export_profile\":\"odt\"", "\"export_profile\":\"other\"");
        if (test == "partial")
            artifact.replace("false", "true");
        if (test == "format")
            artifact.replace("\"target\":\"odt\"", "\"target\":\"pdf\"");
        if (test != "missingArtifact")
            event(artifact);
        if (test == "duplicate")
            event(artifact);
    }
    if (test == "lateError") {
        event(
            R"("event":"diagnostic","severity":"error","code":"E0601","message":"failed","file":null,"span":null)");
        event(
            R"("event":"operation_finished","exit_code":4,"success":false,"errors":1,"infos":0,"warnings":0)");
        return 4;
    }
    if (test == "noTerminal")
        return 0;
    auto terminal =
        QByteArray(
            R"("event":"operation_finished","exit_code":0,"success":true,"errors":0,"warnings":0,"infos":)") +
        (build ? "0" : "1");
    if (test == "counts")
        terminal.replace("\"infos\":1", "\"infos\":0");
    if (test == "terminalMismatch")
        terminal.replace("\"success\":true", "\"success\":false");
    event(terminal);
    if (test == "doubleTerminal")
        event(terminal);
    if (test == "trailing")
        send("{");
    if (test == "crash")
        std::raise(SIGKILL);
    return test == "wrongExit" ? 4 : 0;
}
