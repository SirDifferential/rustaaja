#pragma once
#include "project/documents.h"

namespace rustaaja {
struct Query {
    QString text;
    bool sensitive = false, whole = false, project = false, otherFiles = false, extras = false;
};
struct SearchFile {
    QString path;
    bool manuscript = false, formatted = false;
    quint64 revision = 0;
    Source disk;
    QByteArray bytes;
    QString visible, skipped;
};
struct Hit {
    int file, start, end, line;
};
struct Replacement {
    int file, count, at, end;
    QByteArray bytes;
    QString warning;
};
struct Search {
    Query query;
    QString root, error;
    Registry registry;
    QMap<QString, Entry> inventory;
    QList<SearchFile> files;
    QList<Hit> hits;
    int skipped = 0;
    void add(Documents &docs, const QString &path, bool manuscript, bool formatted);
    void run();
    QString check(const ProjectFiles &disk, Documents &docs, int only = -1) const;
    QList<Replacement> plan(QString replacement, int single, QString &problem) const;
    QString apply(const ProjectFiles &disk, Documents &docs, const QList<Replacement> &changes,
                  QStringList &completed) const;
};
} // namespace rustaaja
