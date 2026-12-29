#pragma once
#include <QJsonObject>
#include <QObject>

namespace rustaaja {
QString locateCli(const QString &configured);

// One client per project session. Arguments start with the subcommand.
// For init the root names the destination and arguments contains just "init".
struct Request {
    QString root;
    QStringList arguments;
    quint64 revision = 0;
};

enum class Outcome {
    Success,
    Rejected,
    LaunchError,
    ProtocolError,
    Crashed,
    Cancelled,
    Stale,
    CleanupError
};

struct Result {
    quint64 generation = 0;
    Request request;
    Outcome outcome = Outcome::LaunchError;
    int exitCode = -1;
    QString message;
    QByteArray standardError;
    bool logTruncated = false;
    QList<QJsonObject> events;
    // Available only after a fully verified, current build.
    QList<QJsonObject> artifacts;
};

class Job;
class CliClient final : public QObject {
    Q_OBJECT
  public:
    explicit CliClient(QString executable = {}, QObject *parent = nullptr);
    ~CliClient() override;
    // Zero means busy. Accepted requests complete asynchronously.
    quint64 start(Request request);
    bool busy() const { return active != nullptr; }
    void cancel();
    void invalidate();
  signals:
    void phaseStarted(quint64 generation, QString phase);
    void finished(rustaaja::Result result);

  private:
    friend class Job;
    QString configured;
    quint64 serial = 0;
    Job *active = nullptr;
};
} // namespace rustaaja
Q_DECLARE_METATYPE(rustaaja::Result)
