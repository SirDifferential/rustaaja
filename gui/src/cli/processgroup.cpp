#include "cli/processgroup.h"
#include <cerrno>
#include <csignal>
#include <sys/prctl.h>
#include <sys/wait.h>
#include <unistd.h>

namespace rustaaja {
bool ProcessGroup::prepare(QProcess &process) {
    // Orphaned validators are adopted here if the compiler dies first.
    if (::prctl(PR_SET_CHILD_SUBREAPER, 1, 0, 0, 0) != 0)
        return false;
    process.setChildProcessModifier([] {
        if (::setsid() < 0)
            ::_exit(125);
    });
    return true;
}
bool ProcessGroup::confirm(qint64 pid) {
    if (pid <= 1 || pid == ::getpgrp() || ::getsid(pid) != pid || ::getpgid(pid) != pid)
        return false;
    id = static_cast<int>(pid);
    return true;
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
