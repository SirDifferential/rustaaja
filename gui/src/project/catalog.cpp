#include "project/catalog.h"
#include <QStringDecoder>
#include <toml++/toml.hpp>
namespace rustaaja {
namespace {
struct Invalid {
    QString reason;
};
QString text(const toml::node &node) {
    if (!node.is_string())
        throw Invalid{"Expected a string."};
    QStringDecoder decoder(QStringDecoder::Utf8, QStringConverter::Flag::ConvertInitialBom);
    const QString s = decoder(QByteArray::fromStdString(node.as_string()->get()));
    if (s.trimmed().isEmpty())
        throw Invalid{"Empty title or name."};
    return s;
}
QString field(const toml::table &t, const char *key) {
    auto node = t.get(key);
    if (!node)
        throw Invalid{"Missing " + QString(key) + "."};
    return text(*node);
}
bool flag(const toml::table &t, const char *key, bool fallback) {
    auto node = t.get(key);
    if (!node)
        return fallback;
    if (!node->is_boolean())
        throw Invalid{QString(key) + " must be a boolean."};
    return node->as_boolean()->get();
}
void fields(const toml::table &t, QStringList allowed) {
    for (auto &[key, value] : t) {
        auto name = QString::fromStdString(std::string(key.str()));
        if (!allowed.contains(name))
            throw Invalid{"Unknown structure field " + name};
    }
}
enum class Level { Part, Chapter, Back, Scene };
struct Manifest {
    QMap<QString, Registration> items;
    QMap<QString, QStringList> order;
    int number = 0;
    QString first;
    void load(const toml::table &parent, const char *key, const QString &base, Level level,
              bool active) {
        auto nodes = parent.get(key);
        if (!nodes && (!active || level == Level::Back))
            return;
        if (!nodes || !nodes->is_array())
            throw Invalid{"Expected an array for " + QString(key) + "."};
        for (auto &node : *nodes->as_array()) {
            const bool scene = level == Level::Scene;
            auto table = node.as_table();
            if (!table && !(scene && node.is_string()))
                throw Invalid{"Invalid entry in " + QString(key) + "."};
            QString name = table ? field(*table, scene ? "file" : "directory") : text(node);
            if (!ProjectFiles::component(name) || (scene && !name.endsWith(".txt")))
                throw Invalid{"Invalid path in " + QString(key) + "."};
            QString path = base + "/" + name;
            if (items.contains(path))
                throw Invalid{"Duplicate registration of " + path};
            Registration r;
            if (table) {
                if (scene)
                    fields(*table, {"file", "enabled", "separator_after"});
                else if (level == Level::Part)
                    fields(*table, {"directory", "title", "chapters", "enabled"});
                else
                    fields(*table, {"directory", "title", "numbered", "scenes", "enabled"});
            }
            r.scene = scene;
            r.enabled = !table || flag(*table, "enabled", true);
            r.active = active && r.enabled;
            if (scene) {
                if (table && table->contains("separator_after")) {
                    r.separator = field(*table, "separator_after");
                    if (!QStringList{"none", "space", "default", "image", "rule"}.contains(
                            r.separator))
                        throw Invalid{"Invalid separator for " + path};
                }
                if (r.active && first.isEmpty())
                    first = path;
            } else if (level == Level::Part) {
                r.title = r.heading = field(*table, "title");
            } else {
                if (table->contains("title"))
                    r.title = r.heading = field(*table, "title");
                bool numbered = r.numbered = flag(*table, "numbered", r.heading.isEmpty());
                if ((level == Level::Back && numbered) || (!numbered && r.heading.isEmpty()))
                    throw Invalid{"Invalid heading for " + path};
                if (r.active && numbered) {
                    auto prefix = QString("Chapter %1").arg(++number);
                    r.heading = r.heading.isEmpty() ? prefix : prefix + " — " + r.heading;
                }
            }
            order[base] << path;
            items.insert(path, r);
            if (level == Level::Part)
                load(*table, "chapters", path, Level::Chapter, r.active);
            else if (!scene)
                load(*table, "scenes", path, Level::Scene, r.active);
        }
    }
};
toml::table parse(const ProjectFiles &files, const QString &path) {
    auto source = files.read(path, 8 * 1024 * 1024);
    if (source.missing)
        throw Invalid{"File missing."};
    if (!source.error.isEmpty())
        throw Invalid{source.error};
    if (!source.bytes.isValidUtf8())
        throw Invalid{"Invalid UTF-8."};
    try {
        return toml::parse(source.bytes.toStdString());
    } catch (const toml::parse_error &e) {
        auto start = e.source().begin;
        throw Invalid{QString("TOML line %1, column %2. %3")
                          .arg(start.line)
                          .arg(start.column)
                          .arg(QString::fromUtf8(e.description().data(), e.description().size()))};
    }
}
} // namespace
QString Catalog::validateStructure(const QByteArray &bytes) {
    if (bytes.size() > 8 * 1024 * 1024 || !bytes.isValidUtf8())
        return "Invalid or oversized structure.toml.";
    try {
        auto t = toml::parse(bytes.toStdString());
        fields(t, {"parts", "backmatter"});
        Manifest check;
        check.load(t, "parts", "manuscript", Level::Part, true);
        check.load(t, "backmatter", "backmatter", Level::Back, true);
        return {};
    } catch (const Invalid &e) {
        return e.reason;
    } catch (const toml::parse_error &) {
        return "Cannot parse structure.toml.";
    }
}
Catalog::Catalog(const ProjectFiles &files) : disk(files.scan()) {
    QStringList configs = {"book.toml", "structure.toml", "markup.toml"};
    for (auto &path : disk.children.value("export-profiles"))
        if (path.endsWith(".toml"))
            configs << path;
    for (auto &path : configs) {
        try {
            auto t = parse(files, path);
            if (path == "book.toml") {
                unsupported =
                    !t["schema_version"].is_integer() || t["schema_version"].value_or(0) != 1;
                if (unsupported)
                    throw Invalid{"Unsupported or missing schema version."};
                auto book = t["book"].as_table();
                if (!book)
                    throw Invalid{"Missing book metadata."};
                title = field(*book, "title");
                field(*book, "author");
                field(*book, "language");
            } else if (path == "structure.toml") {
                fields(t, {"parts", "backmatter"});
                Manifest manifest;
                manifest.load(t, "parts", "manuscript", Level::Part, true);
                manifest.load(t, "backmatter", "backmatter", Level::Back, true);
                registered = manifest.items;
                firstScene = manifest.first;
                hasStructure = true;
                for (auto it = manifest.order.cbegin(); it != manifest.order.cend(); ++it) {
                    auto &children = disk.children[it.key()];
                    QStringList ordered = it.value();
                    for (const auto &file : std::as_const(children))
                        if (!registered.contains(file))
                            ordered << file;
                    children = ordered;
                }
                for (auto base : {"manuscript", "backmatter"})
                    if (manifest.order.contains(base) && !disk.entries.contains(base))
                        disk.children[""] << base;
            }
        } catch (const Invalid &e) {
            errors.insert(path, e.reason);
        }
    }
}
} // namespace rustaaja
