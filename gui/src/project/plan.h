#pragma once
#include "project/structure.h"
namespace rustaaja {
// Operations are only executed after the whole request has passed preflight.
class FilePlan {
    struct Step {
        QString from, to;
        Entry entry;
        bool deleting = false;
    };
    const ProjectFiles &files;
    const Inventory &disk;
    QList<Step> steps;
    int done = 0;
    QString perform(Step &s, bool reverse);
    QString unlink(const QString &path, const Entry &expected);

  public:
    FilePlan(const ProjectFiles &f, const Inventory &inventory) : files(f), disk(inventory) {}
    void create(QString path, bool directory);
    void move(QString from, QString to);
    void remove(QString from);
    QString execute();
    QString rollback();
    QString finish();
};
} // namespace rustaaja
