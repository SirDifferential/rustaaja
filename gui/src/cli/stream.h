#pragma once
#include "cli/client.h"
#include <QSet>

namespace rustaaja {
class Stream {
  public:
    explicit Stream(Result &result);
    bool feed(QByteArrayView bytes);
    void finish(int exitCode);
    QString error;
    QStringList phases;
    static constexpr int maxLine = 1024 * 1024;

  private:
    bool record(const QJsonObject &obj);
    bool completeBuild() const;
    bool artifact(const QJsonObject &obj);
    Result &result;
    QString command, target, profile, phase;
    bool partial = false, strict = false;
    int sequence = 0, errors = 0, warnings = 0, infos = 0;
    bool terminal = false, success = false, failedPhase = false;
    bool part = false, total = false, initialized = false;
    QSet<QString> completed;
    QList<QJsonObject> candidates;
    QByteArray pending;
    qsizetype received = 0;
    int reportedExit = -1;
};
} // namespace rustaaja
