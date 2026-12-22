#pragma once
#include "project/files.h"
namespace rustaaja {
struct Registration {
    QString heading, title, separator = "default";
    bool numbered = false;
    bool enabled = true, active = true, scene = false;
};
struct Catalog {
    Inventory disk;
    QMap<QString, Registration> registered;
    QMap<QString, QString> errors;
    QString title, firstScene;
    bool hasStructure = false, unsupported = false;
    static QString validateStructure(const QByteArray &bytes);
    explicit Catalog(const ProjectFiles &files);
};
} // namespace rustaaja
