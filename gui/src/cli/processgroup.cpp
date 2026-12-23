#include "cli/processgroup.h"
#include <cerrno>
#include <csignal>
#include <sys/eventfd.h>
#include <sys/prctl.h>
#include <sys/wait.h>
#include <unistd.h>

namespace rustaaja {
// eventfd requires a positive counter. Keep errno values above the PID range.
static constexpr quint64 sessionError = quint64(1) << 32;

ProcessGroup::~ProcessGroup() {
    if (receipt >= 0)
        ::close(receipt);
}
bool ProcessGroup::prepare(QProcess &process) {
    // Orphaned validators are adopted here if the compiler dies first.
    if (::prctl(PR_SET_CHILD_SUBREAPER, 1, 0, 0, 0) != 0)
        return false;
    // A short-lived compiler may already be gone when Qt delivers started().
    // Report setsid's result before exec, using only fork-safe operations.
    receipt = ::eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
    if (receipt < 0)
        return false;
    process.setChildProcessModifier([fd = receipt] {
        const auto session = ::setsid();
        const quint64 result = session < 0 ? sessionError + errno : session;
        ssize_t written;
        do {
            written = ::write(fd, &result, sizeof(result));
        } while (written < 0 && errno == EINTR);
        if (session < 0 || written != sizeof(result))
            ::_exit(125);
    });
    return true;
}
QString ProcessGroup::confirm(qint64 pid) {
    if (id)
        return id == pid ? QString() : QStringLiteral("Compiler PID changed.");
    quint64 session = 0;
    ssize_t count;
    do {
        count = ::read(receipt, &session, sizeof(session));
    } while (count < 0 && errno == EINTR);
    if (count != sizeof(session))
        return "Missing compiler session confirmation.";
    if (session >= sessionError)
        return "Cannot create compiler session: " + qt_error_string(int(session - sessionError));
    if (pid <= 1 || pid == ::getpgrp() || session != quint64(pid))
        return QString("Compiler session %1 does not match process %2.").arg(session).arg(pid);
    id = static_cast<int>(pid);
    return {};
}
ProcessGroup::State ProcessGroup::descendants() const {
    if (!id)
        return Empty;
    for (;;) {
        int status;
        const pid_t child = ::waitpid(-id, &status, WNOHANG);
        if (child > 0 || (child < 0 && errno == EINTR))
            continue;
        if (!child)
            return Alive;
        return errno == ECHILD ? Empty : Uncertain;
    }
}
bool ProcessGroup::signal(int number, bool leaderFinished) {
    if (!id || id == ::getpgrp())
        return false;
    // QProcess owns the leader until finished(). After that, only signal a
    // group still pinned by a live, adopted child. No timer trusts a bare PID.
    if (leaderFinished) {
        auto state = descendants();
        if (state != Alive)
            return state == Empty;
    } else if (::getsid(id) != id || ::getpgid(id) != id)
        return false;
    return ::kill(-id, number) == 0 || errno == ESRCH;
}
} // namespace rustaaja
