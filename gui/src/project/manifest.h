#pragma once
#include "project/structure.h"
#include <toml++/toml.hpp>
namespace rustaaja {
QByteArray renderManifest(const QByteArray &source, const toml::table &original,
                          const toml::table &updated, const QMap<QString, QString> &moves);
}
