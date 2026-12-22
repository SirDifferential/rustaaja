#pragma once
#include <QProcess>

namespace rustaaja {
// Linux only. One new session per compiler. Never wait for unrelated children.
class ProcessGroup {
    int id = 0;

  public:
    static bool prepare(QProcess &process);
    bool confirm(qint64 pid);
    bool signal(int number, bool leaderFinished);
    enum State { Empty, Alive, Uncertain };
    State descendants() const;
};
} // namespace rustaaja
