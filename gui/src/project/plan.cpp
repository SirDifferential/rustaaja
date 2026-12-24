#include "project/plan.h"
#include <QScopeGuard>
#include <QUuid>
#include <cstring>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace rustaaja {
namespace {
QString failure() { return QString::fromLocal8Bit(std::strerror(errno)); }
bool same(const struct stat &s, const Entry &e) {
    if (s.st_dev != e.stamp.device || s.st_ino != e.stamp.inode)
        return false;
    if (e.type == Entry::Directory)
        return S_ISDIR(s.st_mode);
    return S_ISREG(s.st_mode) && s.st_nlink == 1 && s.st_size == e.size &&
           s.st_mtim.tv_sec == e.stamp.seconds && s.st_mtim.tv_nsec == e.stamp.nanos;
}
QByteArray leaf(const QString &p) { return p.section('/', -1).toUtf8(); }
} // namespace
void FilePlan::create(QString path, bool directory) {
    steps.append({{}, path, {directory ? Entry::Directory : Entry::File}});
}
void FilePlan::move(QString from, QString to) {
    steps.append({from, to, disk.entries.value(from)});
}
void FilePlan::remove(QString from) {
    auto temp = childPath(parentPath(from),
                          ".rustaaja-delete-" + QUuid::createUuid().toString(QUuid::Id128));
    steps.append({from, temp, disk.entries.value(from), true});
}
QString FilePlan::unlink(const QString &path, const Entry &expected) {
    int parent = files.parentOf(path);
    if (parent < 0)
        return failure();
    auto close = qScopeGuard([&] { ::close(parent); });
    struct stat s {};
    if (::fstatat(parent, leaf(path), &s, AT_SYMLINK_NOFOLLOW) != 0 || !same(s, expected))
        return "Item changed. Left in place.";
    if (::unlinkat(parent, leaf(path), expected.type == Entry::Directory ? AT_REMOVEDIR : 0) != 0)
        return failure();
    return {};
}
QString FilePlan::perform(Step &step, bool reverse) {
    if (reverse && step.from.isEmpty())
        return unlink(step.to, step.entry);
    auto dest = reverse ? step.from : step.to;
    auto src = reverse ? step.to : step.from;
    int target = files.parentOf(dest);
    if (target < 0)
        return failure();
    auto closeTarget = qScopeGuard([&] { ::close(target); });
    struct stat s {};
    if (src.isEmpty()) {
        if (step.entry.type == Entry::Directory) {
            if (::mkdirat(target, leaf(dest), 0755) != 0)
                return failure();
        } else {
            int fd = ::openat(target, leaf(dest),
                              O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0644);
            if (fd < 0)
                return failure();
            ::close(fd);
        }
        if (::fstatat(target, leaf(dest), &s, AT_SYMLINK_NOFOLLOW) != 0) {
            // The new item exists but its identity is unknown. A rollback
            // must report the path and refuse to unlink it blindly.
            ++done;
            return failure();
        }
        step.entry.stamp = {s.st_dev, s.st_ino, s.st_mtim.tv_sec, s.st_mtim.tv_nsec, s.st_mode};
        return {};
    }
    int source = files.parentOf(src);
    if (source < 0)
        return failure();
    auto closeSource = qScopeGuard([&] { ::close(source); });
    if (::fstatat(source, leaf(src), &s, AT_SYMLINK_NOFOLLOW) != 0 || !same(s, step.entry))
        return "Source changed.";
    if (::renameat2(source, leaf(src), target, leaf(dest), RENAME_NOREPLACE) != 0)
        return failure();
    return {};
}
QString FilePlan::execute() {
    ProjectFiles current(files.path());
    struct stat a {
    }, b{};
    if (::fstat(files.root, &a) || ::fstat(current.root, &b) || a.st_dev != b.st_dev ||
        a.st_ino != b.st_ino)
        return "Project directory changed.";
    auto fresh = files.scan();
    if (!fresh.warnings.isEmpty() || fresh.entries != disk.entries ||
        fresh.protectedPaths != disk.protectedPaths)
        return "Project changed. Review the tree and retry.";
    for (auto &step : steps) {
        auto error = perform(step, false);
        if (!error.isEmpty())
            return step.to + " — " + error;
        ++done;
    }
    return {};
}
QString FilePlan::rollback() {
    QStringList errors;
    while (done) {
        auto &step = steps[--done];
        auto error = perform(step, true);
        if (!error.isEmpty())
            errors << step.to + (step.from.isEmpty() ? QString() : " → " + step.from) + " — " +
                          error;
    }
    return errors.join("\n");
}
QString FilePlan::finish() {
    QStringList errors;
    for (const auto &step : steps) {
        if (!step.deleting)
            continue;
        // Only remove the individually confirmed entries, deepest first.
        for (auto i = disk.entries.cend(); i != disk.entries.cbegin();) {
            --i;
            if (!inside(i.key(), step.from))
                continue;
            auto path = step.to + i.key().mid(step.from.size());
            auto error = unlink(path, i.value());
            if (!error.isEmpty())
                errors << path + " — " + error;
        }
    }
    return errors.join("\n");
}
} // namespace rustaaja
