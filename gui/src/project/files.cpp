#include "project/files.h"
#include <QFile>
#include <QScopeGuard>
#include <QStringDecoder>
#include <QTemporaryFile>
#include <algorithm>
#include <cerrno>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
namespace rustaaja {
namespace {
Stamp stamp(const struct stat &s) {
    return {s.st_dev, s.st_ino, s.st_mtim.tv_sec, s.st_mtim.tv_nsec, s.st_mode};
}
QString systemError() { return QString::fromLocal8Bit(std::strerror(errno)); }
constexpr int directoryFlags = O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW;
int child(int parent, const QString &name) {
    if (parent < 0 || !ProjectFiles::component(name))
        return -1;
    return ::openat(parent, name.toUtf8(), directoryFlags);
}
const QStringList compilerRoots = {"dedication.txt", "manuscript",     "backmatter",
                                   "assets",         "book.toml",      "structure.toml",
                                   "markup.toml",    "export-profiles"};
// Takes ownership of fd. All inspection stays relative to open directories.
void visit(Inventory &out, int fd, const QString &base, int depth, ProjectFiles::Scope scope) {
    if (fd < 0) {
        out.warnings << "Cannot open folder " + base;
        return;
    }
    auto dir = ::fdopendir(fd);
    if (!dir) {
        ::close(fd);
        out.warnings << "Cannot list folder " + base;
        return;
    }
    QStringList names;
    for (;;) {
        errno = 0;
        auto raw = ::readdir(dir);
        if (!raw) {
            if (errno)
                out.warnings << "Incomplete folder listing " + base;
            break;
        }
        QByteArray bytes(raw->d_name);
        if (bytes == ".git" || bytes == ".rustaaja-gui") {
            if (!base.isEmpty())
                out.protectedPaths << base;
            continue;
        }
        if (bytes == "." || bytes == "..")
            continue;
        QStringDecoder decoder(QStringDecoder::Utf8, QStringConverter::Flag::Stateless |
                                                         QStringConverter::Flag::ConvertInitialBom);
        const QString name = decoder(bytes);
        if (decoder.hasError() || !ProjectFiles::component(name)) {
            out.warnings << "Invalid filename in " + base;
            continue;
        }

        if (base.isEmpty() && (name == "build" || (scope == ProjectFiles::Scope::CompilerInputs &&
                                                   !compilerRoots.contains(name))))
            continue;
        names << name;
    }
    std::sort(names.begin(), names.end(), [&](const QString &a, const QString &b) {
        if (base.isEmpty() && compilerRoots.indexOf(a) != compilerRoots.indexOf(b))
            return compilerRoots.indexOf(a) < compilerRoots.indexOf(b);
        return a < b;
    });
    for (const auto &name : names) {
        auto path = base.isEmpty() ? name : base + "/" + name;
        struct stat st {};
        Entry entry{Entry::Blocked};
        if (::fstatat(fd, name.toUtf8(), &st, AT_SYMLINK_NOFOLLOW) == 0) {
            if (S_ISDIR(st.st_mode))
                entry = {Entry::Directory, 0, stamp(st)};
            else if (S_ISREG(st.st_mode) && st.st_nlink == 1)
                entry = {Entry::File, st.st_size, stamp(st)};
            entry.changed = st.st_ctim.tv_sec;
            entry.changedNs = st.st_ctim.tv_nsec;
        }
        out.entries.insert(path, entry);
        out.children[base] << path;
        if (entry.type == Entry::Directory) {
            if (depth >= 128)
                out.warnings << "Folder nesting limit reached at " + path;
            else
                visit(out, child(fd, name), path, depth + 1, scope);
        }
    }
    ::closedir(dir);
}
} // namespace
bool ProjectFiles::otherFile(const QString &path) {
    auto first = path.section('/', 0, 0);
    return component(first) && !compilerRoots.contains(first) && first != "build" &&
           first != ".git" && first != ".rustaaja-gui";
}
bool ProjectFiles::component(const QString &s) {
    return !s.isEmpty() && s != "." && s != ".." && s.isValidUtf16() && !s.contains('/') &&
           !s.contains('\\') && !s.contains(QChar::Null);
}
ProjectFiles::ProjectFiles(const QString &path, std::function<QString(QString)> hook)
    : absolute(path), beforeCommit(std::move(hook)) {
    if (!path.startsWith('/'))
        return;
    root = ::open("/", directoryFlags);
    for (const auto &part : path.mid(1).split('/')) {
        if (root < 0)
            break;
        int next = child(root, part);
        ::close(root);
        root = next;
    }
}
ProjectFiles::~ProjectFiles() {
    if (root >= 0)
        ::close(root);
}
Inventory ProjectFiles::scan(Scope scope) const {
    Inventory out;
    // Open a fresh directory description so successive scans start at offset zero.
    visit(out, ::openat(root, ".", directoryFlags), "", 0, scope);
    return out;
}
int ProjectFiles::parentOf(const QString &relative) const {
    auto parts = relative.split('/');
    if (root < 0 || !component(parts.takeLast())) {
        errno = EINVAL;
        return -1;
    }
    int parent = ::openat(root, ".", directoryFlags);
    for (const auto &part : parts) {
        if (parent < 0)
            return -1;
        if (!component(part)) {
            ::close(parent);
            errno = EINVAL;
            return -1;
        }
        int next = child(parent, part);
        int error = errno;
        ::close(parent);
        errno = error;
        parent = next;
    }
    return parent;
}
Source ProjectFiles::read(const QString &relative, qint64 limit) const {
    int parent = parentOf(relative);
    if (parent < 0) {
        if (errno == ENOENT)
            return {{}, {}, {}, true};
        return {{}, systemError()};
    }
    auto closeParent = qScopeGuard([&] { ::close(parent); });
    auto leaf = relative.section('/', -1).toUtf8();
    struct stat expected {};
    if (::fstatat(parent, leaf, &expected, AT_SYMLINK_NOFOLLOW) != 0) {
        if (errno == ENOENT)
            return {{}, {}, {}, true};
        return {{}, systemError()};
    }
    if (!S_ISREG(expected.st_mode) || expected.st_nlink != 1)
        return {{}, "Only regular files without links can be opened."};
    int fd = ::openat(parent, leaf, O_NOFOLLOW | O_RDONLY | O_CLOEXEC | O_NONBLOCK | O_NOCTTY);
    if (fd < 0)
        return {{}, systemError()};
    auto closeFile = qScopeGuard([&] { ::close(fd); });
    struct stat st {};
    if (::fstat(fd, &st) != 0 || stamp(st) != stamp(expected) || !S_ISREG(st.st_mode) ||
        st.st_nlink != 1)
        return {{}, "File changed while opening."};
    if (st.st_size > limit)
        return {{}, "File exceeds the editor limit."};
    QFile file;
    if (!file.open(fd, QIODevice::ReadOnly))
        return {{}, file.errorString()};
    // QIODevice reserves for the requested length. Keep cached buffers
    // proportional to the file while still detecting growth during the read.
    auto bytes = file.read(st.st_size + 1);
    if (file.error() != QFile::NoError)
        return {{}, file.errorString()};
    if (bytes.size() != st.st_size || ::fstat(fd, &st) != 0 || stamp(st) != stamp(expected) ||
        st.st_nlink != 1)
        return {{}, "File changed while reading."};
    return {bytes, {}, stamp(st)};
}
QString ProjectFiles::ensureStatsDirectory() const {
    ProjectFiles current(absolute);
    struct stat a {
    }, b{};
    if (::fstat(root, &a) || ::fstat(current.root, &b) || a.st_dev != b.st_dev ||
        a.st_ino != b.st_ino)
        return "Project directory changed.";
    if (::mkdirat(root, ".rustaaja-gui", 0700) != 0 && errno != EEXIST)
        return systemError();
    int fd = child(root, ".rustaaja-gui");
    if (fd < 0)
        return systemError();
    ::close(fd);
    return {};
}
// Roll back only a sidecar created by this edit, with its identity and contents intact.
QString ProjectFiles::discardCreated(const QString &path, Source &expected) const {
    if (expected.missing || !expected.error.isEmpty() || !path.startsWith(".rustaaja-gui/"))
        return "Invalid rollback target.";
    int dir = parentOf(path);
    if (dir < 0)
        return systemError();
    auto closeDir = qScopeGuard([&] { ::close(dir); });
    const auto leaf = path.section('/', -1).toUtf8();
    struct stat st {};
    if (ProjectFiles(absolute).read(path, expected.bytes.size()) != expected ||
        ::fstatat(dir, leaf, &st, AT_SYMLINK_NOFOLLOW) || stamp(st) != expected.stamp ||
        st.st_nlink != 1)
        return "File changed before rollback.";
    if (::unlinkat(dir, leaf, 0))
        return systemError();
    expected = {{}, {}, {}, true};
    return {};
}
QString ProjectFiles::write(const QString &path, const QByteArray &bytes, Source &expected) const {
    if (!expected.error.isEmpty())
        return expected.error;
    int dir = parentOf(path);
    if (dir < 0)
        return systemError();
    auto closeDir = qScopeGuard([&] { ::close(dir); });
    auto leaf = path.section('/', -1).toUtf8();
    // Anchor staging to the open directory. renameat2 never follows a final
    // link and supports exclusive recreation after an explicit user decision.
    QTemporaryFile temp(QString("/proc/self/fd/%1/.rustaaja-XXXXXX").arg(dir));
    if (!temp.open() || temp.write(bytes) != bytes.size() || !temp.flush())
        return temp.errorString();
    auto staged = temp.fileName().section('/', -1).toUtf8();
    if (staged.isEmpty())
        return temp.errorString();
    if (!expected.missing && ::fchmod(temp.handle(), expected.stamp.mode & 0777) != 0)
        return systemError();
    if (::fsync(temp.handle()) != 0)
        return systemError();
    if (beforeCommit) {
        auto error = beforeCommit(path);
        if (!error.isEmpty())
            return error;
    }
    ProjectFiles current(absolute);
    int check = current.parentOf(path);
    if (check < 0)
        return systemError();
    auto closeCheck = qScopeGuard([&] { ::close(check); });
    struct stat a {
    }, b{};
    if (::fstat(dir, &a) || ::fstat(check, &b) || a.st_dev != b.st_dev || a.st_ino != b.st_ino)
        return "Project directory changed.";
    auto actual = current.read(path, expected.bytes.size());
    if (actual != expected)
        return "File changed before commit. Review the external version.";
    if (::fstat(temp.handle(), &a) || ::fstatat(dir, staged, &b, AT_SYMLINK_NOFOLLOW) ||
        a.st_ino != b.st_ino || a.st_dev != b.st_dev || b.st_nlink != 1)
        return "Temporary file changed.";
    if (::renameat2(dir, staged, dir, leaf, expected.missing ? RENAME_NOREPLACE : 0) != 0)
        return systemError();
    temp.setAutoRemove(false);
    expected = {bytes, {}, stamp(a)};
    return {};
}
} // namespace rustaaja
