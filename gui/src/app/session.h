#pragma once
#include <QLocalServer>
namespace rustaaja {
// One listening abstract Unix socket is both the lock and the activation endpoint.
class Session : public QObject {
    Q_OBJECT
    QLocalServer server;

  public:
    Session();
    enum Claim { Owned, Duplicate, Failed };
    Claim claim(const QString &canonicalRoot);
    void release() { server.close(); }
    static bool spawn(const QStringList &args);
    static bool activate(const QString &canonicalRoot);
    static QString resolve(const QString &path, bool create, QString &error);
  signals:
    void activationRequested();
};
} // namespace rustaaja
