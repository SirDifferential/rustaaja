#pragma once
#include "project/catalog.h"
#include <optional>
namespace rustaaja {
enum class Action {
    Part,
    Chapter,
    Scene,
    Text,
    Folder,
    Rename,
    Properties,
    Disable,
    Enable,
    Move,
    Remove,
    Reveal
};
struct SavedRegistration {
    int position = 0;
    bool enabled = true, numbered = false;
    std::optional<QString> partTitle, chapterTitle, separator;
    bool operator==(const SavedRegistration &) const = default;
};
struct TreeNames {
    static inline const QString path = ".rustaaja-gui/names.toml";
    Source source;
    QMap<QString, QString> labels;
    QMap<QString, SavedRegistration> saved;
    QString error;
    TreeNames() = default;
    explicit TreeNames(const ProjectFiles &files);
    QString label(const QString &item) const { return labels.value(item, item.section('/', -1)); }
};
struct Mutation {
    Action action;
    QStringList paths;
    QString parent, before, name, title;
    struct FolderSettings {
        QString title;
        bool numbered;
    };
    QMap<QString, FolderSettings> folders;
    std::optional<QString> visualName;
    bool numbered = false;
    QString separator = "default";
    bool confirmed = false;
    explicit Mutation(Action a, QStringList selected = {})
        : action(a), paths(std::move(selected)) {}
};
struct MutationResult {
    QString error;
    QStringList selected;
    QMap<QString, QString> moved;
    bool countUnknown = false;
    bool manifestChanged = false, committed = false, unsafe = false;
    qint64 deletedWords = 0;
};
QString childPath(const QString &parent, const QString &name);
QString parentPath(const QString &path);
bool inside(const QString &path, const QString &base);
QString mapped(const QString &path, const QMap<QString, QString> &moves);
class Structure {
    const ProjectFiles &files;
    Source manifest;

  public:
    Catalog book;
    TreeNames names;
    explicit Structure(const ProjectFiles &files);
    MutationResult apply(const Mutation &request) const;
    QStringList contents(QString root) const;
};
} // namespace rustaaja
