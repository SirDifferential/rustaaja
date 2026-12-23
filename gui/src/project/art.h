#pragma once
#include "project/files.h"
#include <QImage>
namespace rustaaja {
QImage artwork(const QByteArray &bytes, int width = 0);
struct Illustration {
    QString path, alt, caption, crop = "center";
    bool full = false;
    int width = 100;
    QByteArray directive() const;
    QString prepare(const ProjectFiles &files, QString external = {}) const;
};
} // namespace rustaaja
