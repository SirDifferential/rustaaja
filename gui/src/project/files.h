#pragma once
#include <QMap>
#include <QStringList>
namespace rustaaja {
struct Entry {
    enum Type { File, Directory, Blocked, Missing } type = Missing;
    qint64 size = 0;
};
struct Inventory {
    QMap<QString, Entry> entries;
    QMap<QString, QStringList> children;
    QStringList warnings;
};
struct Source {
    QByteArray bytes;
    QString error;
};
class ProjectFiles {
    int root = -1;

  public:
    explicit ProjectFiles(const QString &canonicalRoot);
    ~ProjectFiles();
    ProjectFiles(const ProjectFiles &) = delete;
    ProjectFiles &operator=(const ProjectFiles &) = delete;
    static bool component(const QString &name);
    Inventory scan() const;
    Source read(const QString &relative, qint64 limit) const;
};
} // namespace rustaaja
