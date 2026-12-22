#include "project/files.h"
#include <QFile>
#include <QStringDecoder>
#include <algorithm>
#include <cerrno>
#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
namespace rustaaja {
namespace {
constexpr int directoryFlags = O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW;
int child(int parent, const QString &name) {
    if (parent < 0 || !ProjectFiles::component(name))
        return -1;
    return ::openat(parent, name.toUtf8(), directoryFlags);
}
const QStringList roots = {"dedication.txt", "manuscript",  "backmatter",
                           "notes",          "assets",      "book.toml",
                           "structure.toml", "markup.toml", "export-profiles"};
// Takes ownership of fd. All inspection stays relative to open directories.
void visit(Inventory &out, int fd, const QString &base, int depth) {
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
        if (bytes == "." || bytes == ".." || bytes == ".git" || bytes == ".rustaaja-gui")
            continue;
        QStringDecoder decoder(QStringDecoder::Utf8, QStringConverter::Flag::Stateless |
                                                         QStringConverter::Flag::ConvertInitialBom);
        const QString name = decoder(bytes);
        if (decoder.hasError() || !ProjectFiles::component(name)) {
            out.warnings << "Invalid filename in " + base;
            continue;
        }

        if (base.isEmpty() && !roots.contains(name))
            continue;
        names << name;
    }
    std::sort(names.begin(), names.end(), [&](const QString &a, const QString &b) {
        return base.isEmpty() ? roots.indexOf(a) < roots.indexOf(b) : a < b;
    });
    for (const auto &name : names) {
        auto path = base.isEmpty() ? name : base + "/" + name;
        struct stat st {};
        Entry entry{Entry::Blocked};
        if (::fstatat(fd, name.toUtf8(), &st, AT_SYMLINK_NOFOLLOW) == 0) {
            if (S_ISDIR(st.st_mode))
                entry.type = Entry::Directory;
            else if (S_ISREG(st.st_mode) && st.st_nlink == 1)
                entry = {Entry::File, st.st_size};
        }
        out.entries.insert(path, entry);
        out.children[base] << path;
        if (entry.type == Entry::Directory) {
            if (depth >= 128)
                out.warnings << "Folder nesting limit reached at " + path;
            else
                visit(out, child(fd, name), path, depth + 1);
        }
    }
    ::closedir(dir);
}
} // namespace
bool ProjectFiles::component(const QString &s) {
    return !s.isEmpty() && s != "." && s != ".." && s.isValidUtf16() && !s.contains('/') &&
           !s.contains('\\') && !s.contains(QChar::Null);
}
ProjectFiles::ProjectFiles(const QString &path) {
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
Inventory ProjectFiles::scan() const {
    Inventory out;
    // Open a fresh directory description so successive scans start at offset zero.
    visit(out, ::openat(root, ".", directoryFlags), "", 0);
    return out;
}
Source ProjectFiles::read(const QString &relative, qint64 limit) const {
    auto parts = relative.split('/');
    auto name = parts.takeLast();
    if (root < 0 || !component(name))
        return {{}, "Invalid path."};
    int parent = root;
    for (const auto &part : parts) {
        int next = child(parent, part);
        if (parent != root)
            ::close(parent);
        if (next < 0)
            return {{}, "Folder is missing or unsafe."};
        parent = next;
    }
    // Reject devices before opening and verify the identity again on the descriptor.
    struct stat expected {};
    const auto leaf = name.toUtf8();
    if (::fstatat(parent, leaf, &expected, AT_SYMLINK_NOFOLLOW) != 0 ||
        !S_ISREG(expected.st_mode) || expected.st_nlink != 1) {
        if (parent != root)
            ::close(parent);
        return {{}, "File is missing or unsafe."};
    }
    int fd = ::openat(parent, leaf, O_NOFOLLOW | O_RDONLY | O_CLOEXEC | O_NONBLOCK | O_NOCTTY);
    if (parent != root)
        ::close(parent);
    if (fd < 0)
        return {{}, "File is missing or unsafe."};
    struct stat st {};
    if (::fstat(fd, &st) != 0 || st.st_dev != expected.st_dev || st.st_ino != expected.st_ino ||
        !S_ISREG(st.st_mode) || st.st_nlink != 1) {
        ::close(fd);
        return {{}, "Only regular files without links can be opened."};
    }
    QFile file;
    if (!file.open(fd, QIODevice::ReadOnly, QFileDevice::AutoCloseHandle)) {
        ::close(fd);
        return {{}, "Cannot open file."};
    }
    if (st.st_size > limit)
        return {{}, "File exceeds the preview limit."};
    auto data = file.read(limit + 1);
    if (file.error() != QFile::NoError || data.size() != st.st_size)
        return {{}, "Could not read the complete file."};
    return {data, {}};
}
} // namespace rustaaja
