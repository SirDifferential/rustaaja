#pragma once
#include <QProcess>

namespace rustaaja {
// Linux only. One new session per compiler. Never wait for unrelated children.
class ProcessGroup {
    Q_DISABLE_COPY(ProcessGroup)
    int id = 0;
    int receipt = -1;

  public:
    ProcessGroup() = default;
    ~ProcessGroup();
    bool prepare(QProcess &process);
    QString confirm(qint64 pid);
    bool signal(int number, bool leaderFinished);
    enum State { Empty, Alive, Uncertain };
    State descendants() const;
};
} // namespace rustaaja
