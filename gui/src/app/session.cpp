#include "app/session.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QLocalSocket>
#include <QProcess>
#include <QTimer>
#include <cerrno>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

namespace rustaaja {
namespace {
QString endpoint(const QString &root) {
    auto hash = QCryptographicHash::hash(root.toUtf8(), QCryptographicHash::Sha256);
    return QString("rustaaja-%1-%2").arg(::geteuid()).arg(QString::fromLatin1(hash.toHex()));
}
bool sameUser(QLocalSocket *socket) {
    struct ucred peer {};
    socklen_t len = sizeof(peer);
    return ::getsockopt(socket->socketDescriptor(), SOL_SOCKET, SO_PEERCRED, &peer, &len) == 0 &&
           peer.uid == ::geteuid();
}
} // namespace
Session::Session() {
    server.setSocketOptions(QLocalServer::AbstractNamespaceOption);
    connect(&server, &QLocalServer::newConnection, this, [this] {
        while (auto peer = server.nextPendingConnection()) {
            bool local = sameUser(peer);
            peer->deleteLater();
            if (local)
                emit activationRequested();
        }
    });
}
bool Session::spawn(const QStringList &args) {
    qint64 pid = 0;
    if (!QProcess::startDetached(QCoreApplication::applicationFilePath(), args, {}, &pid))
        return false;
    // The compiler controller enables Linux child subreaping. A detached
    // window can therefore be our child. Only reap that specific process.
    if (pid > 1 && ::waitpid(pid, nullptr, WNOHANG) == 0) {
        auto timer = new QTimer(QCoreApplication::instance());
        connect(timer, &QTimer::timeout, timer, [timer, pid] {
            auto result = ::waitpid(pid, nullptr, WNOHANG);
            if (result > 0 || (result < 0 && errno != EINTR))
                timer->deleteLater();
        });
        timer->start(1000);
    }
    return true;
}
bool Session::activate(const QString &root) {
    QLocalSocket peer;
    peer.setSocketOptions(QLocalSocket::AbstractNamespaceOption);
    peer.connectToServer(endpoint(root));
    return peer.waitForConnected(250) && sameUser(&peer);
}
Session::Claim Session::claim(const QString &root) {
    if (root.isEmpty() || server.isListening())
        return Failed;
    if (server.listen(endpoint(root)))
        return Owned;
    return activate(root) ? Duplicate : Failed;
}
QString Session::resolve(const QString &path, bool create, QString &error) {
    QFileInfo info(path);
    auto root = info.canonicalFilePath();
    if (create && !info.exists() && !info.isSymLink()) {
        auto parent = info.dir().canonicalPath();
        if (!parent.isEmpty() && !info.fileName().isEmpty())
            return QDir(parent).filePath(info.fileName());
    }
    if (path.isEmpty() || root.isEmpty() || !info.isDir()) {
        error = "Choose an accessible project folder.";
        return {};
    }
    if (!create) {
        for (auto name : {"book.toml", "structure.toml"}) {
            QFileInfo file(QDir(root).filePath(name));
            if (file.isSymLink() || !file.isFile()) {
                error = QString("Choose a project folder containing a regular %1 file.").arg(name);
                return {};
            }
        }
    }
    return root;
}
} // namespace rustaaja
