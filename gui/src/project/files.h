#pragma once
#include <QMap>
#include <QStringList>
#include <functional>
namespace rustaaja {
struct Stamp {
    quint64 device = 0, inode = 0;
    qint64 seconds = 0, nanos = 0;
    unsigned mode = 0;
    bool operator==(const Stamp &) const = default;
};
struct Entry {
    enum Type { File, Directory, Blocked, Missing } type = Missing;
    qint64 size = 0;
    Stamp stamp{};
    qint64 changed = 0, changedNs = 0;
    bool operator==(const Entry &) const = default;
};
struct Inventory {
    QMap<QString, Entry> entries;
    QMap<QString, QStringList> children;
    QStringList warnings, protectedPaths;
};
struct Source {
    QByteArray bytes;
    QString error;
    Stamp stamp{};
    bool missing = false;
    bool operator==(const Source &) const = default;
};
class ProjectFiles {
    int root = -1;
    QString absolute;
    std::function<QString(QString)> beforeCommit;
    friend class FilePlan;
    friend class Delivery;
    int parentOf(const QString &path) const;

  public:
    explicit ProjectFiles(const QString &canonicalRoot, std::function<QString(QString)> hook = {});
    ~ProjectFiles();
    ProjectFiles(const ProjectFiles &) = delete;
    ProjectFiles &operator=(const ProjectFiles &) = delete;
    // A tree key only. Disk paths always remain relative to the project.
    inline static const QString otherRoot = ".";
    static bool otherFile(const QString &path);
    static bool otherDestination(const QString &path) {
        return path == otherRoot || otherFile(path);
    }
    static bool component(const QString &name);
    enum class Scope { Project, CompilerInputs };
    Inventory scan(Scope scope = Scope::Project) const;
    Source read(const QString &relative, qint64 limit) const;
    QString write(const QString &relative, const QByteArray &bytes, Source &expected) const;
    QString discardCreated(const QString &path, Source &expected) const;
    QString ensureStatsDirectory() const;
    QString path() const { return absolute; }
};
} // namespace rustaaja
