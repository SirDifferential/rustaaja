#pragma once
#include "app/preview.h"
#include "spelling/project.h"
#include "project/catalog.h"
#include "project/search.h"
#include "project/structure.h"
#include <QStandardItemModel>
#include <QTreeView>
class QFutureWatcherBase;
namespace rustaaja {
class Browser : public QWidget {
    ProjectFiles files;
    QString key;
    bool known = false;
    QTreeView *tree;
    QStandardItemModel model;
    QMap<QString, QStandardItem *> items;
    QStringList spellingFiles;
    QFutureWatcherBase *spellingScan = nullptr;
    QString current;
    Inventory inventory;
    TreeNames names;
    QMap<QString, Registration> lastRegistered;
    QMap<QString, QStringList> lastOrder;
    QLabel *title, *warning;
    QLabel *selectedWords;
    QMap<QString, QPair<Entry, int>> cached;
    bool counting = false;
    Theme theme;
    void colorRow(QStandardItem *row) const;
    void populate(const Catalog &book, const QString &parent, QStandardItem *item);
    void open(const QModelIndex &index);
    void stepSpellingFile(bool forward);
    void cancelSpellingScan();

  public:
    enum Role {
        Path = Qt::UserRole + 1,
        VisualName,
        Status,
        Heading,
        Kind,
        HasProperties,
        Diagnostic,
        IsScene,
        OriginalTip
    };
    enum State { Inactive, Passed, Unknown, Warning, Error };
    void applyTheme(const Theme &value);
    void diagnostics(const QList<QJsonObject> &events, bool validated);
    Preview *preview;
    ProjectDictionary spelling;
    ProjectTime clock;
    Documents documents;
    std::function<void(QString)> onManuscriptCount;
    bool locked = false;
    QStringList watchPaths() const;
    bool diskChanged() const;
    Search snapshot(Query query);
    bool reveal(const QString &path);
    void updateSelectionCount();
    void updateSizes();
    Browser(const QString &root, Preview *preview, bool created = false);
    QTreeView *view() const { return tree; }
    const ProjectFiles &projectFiles() const { return files; }
    QStringList selection() const;
    Mutation dropBetween(const QStringList &paths, const QModelIndex &target, bool below) const;
    std::function<void(Mutation)> onMutation;
    void refreshStructure(const MutationResult &result, bool created);
    void reload(bool restoreView = true);
    void save() const;
};
} // namespace rustaaja
