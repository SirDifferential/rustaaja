#include "cli/client.h"
#include "cli/processgroup.h"
#include "cli/stream.h"
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QStandardPaths>
#include <QThread>
#include <QTimer>
#include <algorithm>
#include <csignal>
#include <utility>

namespace rustaaja {
namespace {
QString locate(const QString &configured) {
    if (!configured.isEmpty()) {
        QFileInfo file(configured);
        return file.isAbsolute() && file.isFile() && file.isExecutable() ? file.canonicalFilePath()
                                                                         : QString();
    }
    QFileInfo sibling(QCoreApplication::applicationDirPath() + "/rustaaja-cli");
    if (sibling.isFile() && sibling.isExecutable())
        return sibling.canonicalFilePath();
    return QStandardPaths::findExecutable("rustaaja-cli");
}
constexpr int graceMs = 400;
constexpr int logLimit = 64 * 1024;
} // namespace

// Isolate each operation's callbacks, timers and buffers from every later job.
class Job final : public QObject {
    CliClient &client;
    Result result;
    Stream stream;
    QProcess process;
    ProcessGroup group;
    QTimer tick;
    QElapsedTimer stopping;
    bool closed = false, ended = false, killed = false;
    bool failed = false;

    void complete() {
        if (closed)
            return;
        closed = true;
        tick.stop();
        client.active = nullptr;
        deleteLater();
        emit client.finished(std::move(result));
    }
    void fail(Outcome outcome, const QString &why) {
        failed = true;
        result.outcome = outcome;
        result.message = why;
        result.events.clear();
        result.artifacts.clear();
    }
    void drain() {
        QByteArray log = process.readAllStandardError();
        const int room = logLimit - result.standardError.size();
        if (log.size() > room)
            result.logTruncated = true;
        result.standardError += log.left(room);
        const auto bytes = process.readAllStandardOutput();
        if (failed)
            return;
        if (!stream.feed(bytes)) {
            stop(Outcome::ProtocolError, stream.error);
            return;
        }
        for (const auto &name : std::exchange(stream.phases, {})) {
            if (failed || closed)
                break;
            emit client.phaseStarted(result.generation, name);
        }
    }
    void poll() {
        if (ended) {
            const auto state = group.descendants();
            if (state == ProcessGroup::Empty) {
                complete();
                return;
            }
            if (state == ProcessGroup::Uncertain || stopping.elapsed() > graceMs + 3000) {
                fail(Outcome::CleanupError,
                     "Cannot confirm compiler shutdown. Check running tools before editing.");
                complete();
                return;
            }
        }
        if (!killed && stopping.elapsed() >= graceMs) {
            killed = true;
            if (!group.signal(SIGKILL, ended)) {
                fail(Outcome::CleanupError, "Could not stop the compiler group safely.");
                if (!ended)
                    process.kill();
            }
        }
    }
    void beginStop() {
        if (stopping.isValid())
            return;
        stopping.start();
        if (!group.signal(SIGTERM, ended)) {
            fail(Outcome::CleanupError, "Could not verify the compiler process group.");
            if (!ended)
                process.kill();
        }
        tick.start(20);
    }
    void onExit(int code, QProcess::ExitStatus status) {
        ended = true;
        drain();
        result.exitCode = status == QProcess::NormalExit ? code : -1;
        if (!failed) {
            if (status != QProcess::NormalExit)
                fail(Outcome::Crashed, "The compiler stopped unexpectedly.");
            else
                stream.finish(code);
        }
        if (group.descendants() == ProcessGroup::Empty) {
            complete();
            return;
        }
        if (!failed)
            fail(Outcome::CleanupError, "The compiler exited with tools still running.");
        beginStop();
    }
    void launch() {
        if (failed) {
            complete();
            return;
        }
        auto program = locate(client.configured);
        auto &request = result.request;
        auto args = request.arguments;
        QString cmd = args.value(0);
        if (program.isEmpty()) {
            fail(Outcome::LaunchError, "Cannot find rustaaja-cli. Install it beside rustaaja, add "
                                       "it to PATH or specify its absolute path.");
        } else if (!QStringList{"init", "validate", "tree", "stats", "build", "clean"}.contains(
                       cmd) ||
                   (cmd == "init" && args.size() != 1) || request.root.isEmpty() ||
                   !request.root.isValidUtf16() || request.root.contains(QChar::Null) ||
                   std::any_of(args.cbegin(), args.cend(), [](const QString &arg) {
                       return arg.contains(QChar::Null) || !arg.isValidUtf16();
                   })) {
            fail(Outcome::LaunchError, "Invalid compiler request.");
        }
        if (failed) {
            complete();
            return;
        }
        QFileInfo root(request.root);
        const bool init = cmd == "init";
        QString working = init ? root.dir().canonicalPath() : root.canonicalFilePath();
        if (working.isEmpty() || !QFileInfo(working).isDir() ||
            (init && root.fileName().isEmpty())) {
            fail(Outcome::LaunchError, "Choose an accessible project directory.");
            complete();
            return;
        }
        request.root = init ? QDir(working).filePath(root.fileName()) : working;
        if (init)
            args.append(request.root);
        else
            args = QStringList{"--project", working} + args;
        args = QStringList{"--format", "ndjson"} + args;
        if (!ProcessGroup::prepare(process)) {
            fail(Outcome::LaunchError, "Linux process containment is unavailable.");
            complete();
            return;
        }
        process.setWorkingDirectory(working);
        process.setProcessChannelMode(QProcess::SeparateChannels);
        process.setStandardInputFile(QProcess::nullDevice());
        process.start(program, args, QIODevice::ReadOnly);
    }

  public:
    Job(CliClient &owner, Request request, quint64 id)
        : QObject(&owner), client(owner), result(prepare(std::move(request), id)), stream(result) {
        connect(&tick, &QTimer::timeout, this, &Job::poll);
        connect(&process, &QProcess::started, this, [this] {
            if (!group.confirm(process.processId())) {
                fail(Outcome::CleanupError, "Compiler did not start in its own session.");
                process.kill();
                return;
            }
            if (failed)
                beginStop();
        });
        connect(&process, &QProcess::readyReadStandardOutput, this, &Job::drain);
        connect(&process, &QProcess::readyReadStandardError, this, &Job::drain);
        connect(&process, &QProcess::finished, this, &Job::onExit);
        connect(&process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
            if (error == QProcess::FailedToStart) {
                if (!failed)
                    fail(Outcome::LaunchError,
                         "Cannot launch rustaaja-cli. Check permissions or reduce the selection. " +
                             process.errorString());
                complete();
            } else if (error == QProcess::ReadError)
                stop(Outcome::ProtocolError, "Cannot read compiler output.");
        });
        QTimer::singleShot(0, this, &Job::launch);
    }
    static Result prepare(Request request, quint64 id) {
        Result result;
        result.request = std::move(request);
        result.generation = id;
        return result;
    }
    void stop(Outcome outcome, const QString &why) {
        if (closed || failed)
            return;
        fail(outcome, why);
        if (process.state() == QProcess::Running)
            beginStop();
    }
    ~Job() override {
        if (closed)
            return;
        // Last-resort teardown for owners destroyed before asynchronous cancel completes.
        process.disconnect(this);
        if (process.state() == QProcess::Starting)
            process.waitForStarted(1000);
        if (process.state() == QProcess::Running) {
            group.confirm(process.processId());
            if (!group.signal(SIGKILL, false))
                process.kill();
            process.waitForFinished(1000);
        }
        if (process.state() == QProcess::NotRunning) {
            group.signal(SIGKILL, true);
            for (int i = 0; i < 100 && group.descendants() == ProcessGroup::Alive; ++i)
                QThread::msleep(2);
        }
    }
};

CliClient::CliClient(QString executable, QObject *parent)
    : QObject(parent), configured(std::move(executable)) {}
CliClient::~CliClient() { delete active; }
quint64 CliClient::start(Request request) {
    if (active)
        return 0;
    active = new Job(*this, std::move(request), ++serial);
    return serial;
}
void CliClient::cancel() {
    if (active)
        active->stop(Outcome::Cancelled, "Cancelled.");
}
void CliClient::invalidate() {
    if (active)
        active->stop(Outcome::Stale, "Project changed. Discarding obsolete results.");
}
} // namespace rustaaja
