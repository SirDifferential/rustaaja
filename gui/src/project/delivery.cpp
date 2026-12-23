#include "project/delivery.h"
#include <QDir>
#include <QFileInfo>
#include <QScopeGuard>
#include <QUuid>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
namespace rustaaja {
namespace {
QString failure() { return QString::fromLocal8Bit(std::strerror(errno)); }
Entry identity(const struct stat &s) {
    return {S_ISREG(s.st_mode) && s.st_nlink == 1 ? Entry::File : Entry::Blocked,
            s.st_size,
            {s.st_dev, s.st_ino, s.st_mtim.tv_sec, s.st_mtim.tv_nsec, s.st_mode},
            s.st_ctim.tv_sec,
            s.st_ctim.tv_nsec};
}
bool matches(int dir, const QByteArray &name, const Entry &entry) {
    struct stat s {};
    return ::fstatat(dir, name.constData(), &s, AT_SYMLINK_NOFOLLOW) == 0 && identity(s) == entry;
}
} // namespace
QString Delivery::inspect(const QString &path, OutputFile &out) {
    QFileInfo file(path);
    ProjectFiles folder(file.absolutePath());
    struct stat s {};
    if (folder.root < 0 || ::fstat(folder.root, &s))
        return "Cannot access folder. Choose a real directory without links.";
    out = {path, {}, s.st_dev, s.st_ino};
    if (::fstatat(folder.root, file.fileName().toUtf8(), &s, AT_SYMLINK_NOFOLLOW)) {
        if (errno == ENOENT)
            return {};
        return failure();
    }
    out.entry = identity(s);
    if (out.entry.type != Entry::File)
        return "Only ordinary files without links are allowed.";
    return {};
}
QString Delivery::choose(QString root, QString path, QString target, OutputFile &out) {
    QFileInfo file(path);
    if (!file.isAbsolute() || QDir::cleanPath(path) != path ||
        !ProjectFiles::component(file.fileName()) || !path.endsWith("." + target) ||
        file.fileName().size() <= target.size() + 1)
        return "Choose an absolute filename ending in ." + target;
    if (path.startsWith(root + "/")) {
        auto first = path.mid(root.size() + 1).section('/', 0, 0);
        if (first.startsWith('.') ||
            QStringList{"assets", "other-files", "manuscript", "backmatter", "build",
                        "export-profiles", "book.toml", "structure.toml", "markup.toml",
                        "dedication.txt"}
                .contains(first))
            return "Choose a location outside project inputs and compiler output.";
    }
    return inspect(path, out);
}
QString Delivery::published(QString root, QString relative, QString target, OutputFile &out) {
    if (!relative.startsWith("build/") || relative.count('/') != 1 ||
        !ProjectFiles::component(relative.mid(6)) || !relative.endsWith("." + target))
        return "Unexpected compiler output path.";
    auto problem = inspect(root + "/" + relative, out);
    if (!problem.isEmpty())
        return problem;
    if (out.entry.size <= 0)
        return "The published file is missing or empty.";
    return {};
}
QString Delivery::stage() {
    OutputFile check;
    if (!inspect(source.path, check).isEmpty() || check != source)
        return "Compiler output changed.";
    if (!inspect(destination.path, check).isEmpty() || check != destination)
        return "Destination changed since confirmation.";
    QFileInfo input(source.path), output(destination.path);
    ProjectFiles from(input.absolutePath()), to(output.absolutePath());
    int fd = ::openat(from.root, input.fileName().toUtf8(),
                      O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
    if (fd < 0)
        return failure();
    auto closeSource = qScopeGuard([&] { ::close(fd); });
    struct stat s {};
    if (::fstat(fd, &s) || identity(s) != source.entry)
        return "Compiler output changed.";
    dir = ::dup(to.root);
    if (dir < 0 || ::fstat(dir, &s) || s.st_dev != destination.device ||
        s.st_ino != destination.directory)
        return "Destination folder changed.";
    auto name = ".rustaaja-copy-" + QUuid::createUuid().toByteArray(QUuid::Id128);
    int target =
        ::openat(dir, name.constData(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC | O_NOFOLLOW, 0600);
    if (target < 0)
        return failure();
    temporary = name;
    auto closeTarget = qScopeGuard([&] {
        if (!::fstat(target, &s))
            staged = identity(s);
        ::close(target);
    });
    QByteArray bytes(256 * 1024, Qt::Uninitialized);
    qint64 left = source.entry.size;
    while (left > 0) {
        if (cancelled)
            return "Copy cancelled.";
        auto count = ::read(fd, bytes.data(), qMin<qint64>(left, bytes.size()));
        if (count <= 0)
            return "Could not read the entire artifact.";
        for (ssize_t i = 0; i < count;) {
            auto written = ::write(target, bytes.data() + i, count - i);
            if (written <= 0)
                return failure();
            i += written;
        }
        left -= count;
    }
    if (::fsync(target))
        return failure();
    if (::fstat(fd, &s) || identity(s) != source.entry)
        return "Compiler output changed during copy.";
    return {};
}
QString Delivery::commit() {
    OutputFile check;
    if (cancelled)
        return "Copy cancelled.";
    if (!inspect(source.path, check).isEmpty() || check != source)
        return "Compiler output changed during copy.";
    if (!inspect(destination.path, check).isEmpty() || check != destination)
        return "Destination changed during copy.";
    if (staged.type != Entry::File || staged.size != source.entry.size ||
        !matches(dir, temporary, staged))
        return "Staged copy changed.";
    auto leaf = QFileInfo(destination.path).fileName().toUtf8();
    if (::renameat2(dir, temporary.constData(), dir, leaf.constData(),
                    destination.entry.type == Entry::Missing ? RENAME_NOREPLACE : 0))
        return failure();
    temporary.clear();
    return {};
}
Delivery::~Delivery() {
    if (dir >= 0) {
        if (!temporary.isEmpty() && matches(dir, temporary, staged))
            ::unlinkat(dir, temporary.constData(), 0);
        ::close(dir);
    }
}
} // namespace rustaaja
