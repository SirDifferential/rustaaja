#include "project/styles.h"
#include "project/catalog.h"
#include <QRegularExpression>
#include <sstream>
#include <toml++/toml.hpp>
namespace rustaaja {
namespace {
const QString palettePath = ".rustaaja-gui/colors.toml";
constexpr int limit = 8388608;
toml::table parse(const QByteArray &bytes, const QString &path) {
    try {
        return toml::parse(bytes.toStdString());
    } catch (const toml::parse_error &e) {
        throw path + " · " + QString::fromStdString(std::string(e.description()));
    }
}
QByteArray format(const toml::table &table) {
    std::ostringstream stream;
    stream << toml::toml_formatter(table);
    return QByteArray::fromStdString(stream.str()) + "\n";
}
QMap<QString, EditorHighlight> colors(const QByteArray &bytes) {
    QMap<QString, EditorHighlight> out;
    auto table = parse(bytes, palettePath);
    for (auto &[key, node] : table) {
        EditorHighlight highlight;
        auto value = &node;
        if (auto options = node.as_table()) {
            auto opacity = (*options)["opacity"].as_integer();
            if (auto indent = options->get("indent")) {
                if (!indent->is_boolean())
                    throw QString("Invalid editor indent in ") + palettePath;
                highlight.indent = indent->as_boolean()->get();
            }
            value = options->get("color");
            if (!opacity || opacity->get() < 0 || opacity->get() > 100 ||
                options->size() != 1u + bool(value) + highlight.indent.has_value())
                throw QString("Invalid editor highlight in ") + palettePath;
            highlight.opacity = int(opacity->get());
        }
        if (value) {
            auto color = QString::fromStdString(value->value_or(std::string{}));
            if (!QRegularExpression("^#[0-9A-Fa-f]{6}$").match(color).hasMatch())
                throw QString("Invalid editor colour in ") + palettePath;
            highlight.color = QColor(color);
        }
        out.insert(QString::fromStdString(std::string(key.str())), highlight);
    }
    return out;
}
bool profile(const QString &path) {
    return path.startsWith("export-profiles/") && path.count('/') == 1 && path.endsWith(".toml");
}
bool scene(const QString &path) {
    return path == "dedication.txt" ||
           ((path.startsWith("manuscript/") || path.startsWith("backmatter/")) &&
            path.endsWith(".txt"));
}
// Only clear untouched scene histories if an undo or redo can bring the
// obsolete delimiter back. Examine the splice and its immediate neighbours.
bool restoresTag(const Buffer *buffer, const QByteArray &name) {
    if (!buffer)
        return false;
    const auto open = "[" + name + "]", close = "[/" + name + "]";
    for (bool redo : {false, true}) {
        auto bytes = buffer->bytes;
        const auto &chain = redo ? buffer->redo : buffer->undo;
        for (auto it = chain.crbegin(); it != chain.crend(); ++it) {
            auto &put = redo ? it->inserted : it->removed;
            auto &take = redo ? it->removed : it->inserted;
            bytes.replace(it->offset, take.size(), put);
            auto nearby = bytes.mid(qMax<qsizetype>(0, it->offset - close.size()),
                                    2 * close.size() + put.size());
            if (nearby.contains(open) || nearby.contains(close))
                return true;
        }
    }
    return false;
}
// Prefer a surgical edit of a normal table header. Verify the parsed result
// against the typed change, including all unrelated values.
QByteArray rewrite(const QString &path, QByteArray bytes, const std::string &group, QString old,
                   QString name, const toml::table &updated, QStringList &warnings) {
    auto before = parse(bytes, path);
    if (before == updated)
        return bytes;
    auto nl = bytes.contains("\r\n") ? "\r\n" : "\n";
    auto key = QString::fromStdString(group);
    auto table = updated[group][name.toStdString()].as_table();
    auto header = "[" + key + "." + name + "]";
    auto body = table ? format(*table).trimmed().replace("\n", nl) : QByteArray{};
    if (old.isEmpty()) {
        bytes += QByteArray(nl) + header.toUtf8() + nl;
        if (!body.isEmpty())
            bytes += body + nl;
    } else if (auto entry = before[group][old.toStdString()].as_table()) {
        auto lines = bytes.split('\n');
        int first = int(entry->source().begin.line) - 1;
        if (first >= 0 && first < lines.size() && lines[first].trimmed().startsWith("[")) {
            auto &line = lines[first];
            if (!name.isEmpty() && table && *entry == *table) {
                auto at = line.indexOf(old.toUtf8(), line.indexOf('.') + 1);
                if (at >= 0)
                    line.replace(at, old.size(), name.toUtf8());
            } else {
                int last = first;
                for (auto &[k, value] : *entry)
                    last = qMax(last, int(value.source().end.line) - 1);
                if (last < lines.size()) {
                    for (int i = last; i > first; --i)
                        lines.removeAt(i);
                    lines[first] = name.isEmpty() ? QByteArray{} : header.toUtf8() + nl + body;
                }
            }
            bytes = lines.join('\n');
        }
    }
    try {
        if (parse(bytes, path) == updated)
            return bytes;
    } catch (const QString &) {
    }
    warnings << path + " will be reformatted. Comments in this file will be lost.";
    auto result = format(updated);
    if (parse(result, path) != updated)
        throw path + " cannot be safely rewritten.";
    return result;
}
} // namespace
QMap<QString, EditorHighlight> editorColors(const ProjectFiles &files, QString &error) {
    auto src = files.read(palettePath, limit);
    error = src.error;
    try {
        return colors(src.bytes);
    } catch (const QString &e) {
        error = e;
        return {};
    }
}
QMap<QString, Style> styles(const ProjectFiles &files, Documents &docs, QString &error) {
    QMap<QString, Style> result;
    auto palette = editorColors(files, error);
    if (!error.isEmpty())
        return {};
    auto b = docs.find("markup.toml");
    auto bytes = b ? b->bytes : files.read("markup.toml", limit).bytes;
    auto registry = Registry::read(bytes);
    error = registry.error;
    if (!error.isEmpty())
        return {};
    auto t = parse(bytes, "markup.toml");
    for (auto &name : registry.inlines + registry.blocks) {
        const auto display = palette.value(name);
        const bool block = registry.blocks.contains(name);
        result.insert(name, {name, block,
                             t["tags"][name.toStdString()]["whitespace"].value_or(std::string{}) ==
                                 "preserve-lines",
                             display.color, display.opacity, display.indent.value_or(!block)});
    }
    return result;
}
void StylePlan::prepare(const ProjectFiles &files, Documents &docs, QString old, const Style &style,
                        bool definitions) {
    *this = {};
    try {
        auto name = style.name;
        bool removing = name.isEmpty(), renaming = !old.isEmpty() && old != name;
        static const QRegularExpression valid("\\A[a-z][a-z0-9_-]*\\z");
        if ((removing && old.isEmpty()) || (!removing && (!valid.match(name).hasMatch() ||
                                                          name == "image" || name == "pagebreak")))
            throw QString("Use a lowercase tag name. image and pagebreak are reserved.");
        if (style.lines && !style.block)
            throw QString("Preserve lines requires a block style.");
        auto disk = files.scan();
        if (!disk.warnings.empty())
            throw disk.warnings.first();
        inventory = disk.entries;
        auto read = [&](QString path) {
            auto src = files.read(path, limit);
            if (!src.error.isEmpty() || (src.missing && path != palettePath))
                throw path + " · Cannot read file. " + src.error;
            originals.insert(path, src);
            auto b = docs.find(path);
            if (b && b->saved != src)
                throw path + " changed on disk. Reload before continuing.";
            revisions.insert(path, b ? b->revision : 0);
            return b ? b->bytes : src.bytes;
        };
        auto bytes = read("markup.toml");
        auto registry = Registry::read(bytes);
        if (!registry.error.isEmpty())
            throw registry.error;
        auto root = parse(bytes, "markup.toml");
        auto &tags = *root["tags"].as_table();
        auto from = old.toStdString(), to = name.toStdString();
        if (!old.isEmpty() && !tags.contains(from))
            throw QString("Style no longer exists.");
        if (old != name && tags.contains(to))
            throw QString("This style already exists.");
        bool kindChanged = !old.isEmpty() && registry.blocks.contains(old) != style.block;
        if (!old.isEmpty())
            tags.erase(from);
        if (!removing) {
            toml::table tag{{"kind", style.block ? "block" : "inline"}};
            if (style.lines)
                tag.insert("whitespace", "preserve-lines");
            else if (!old.isEmpty() &&
                     parse(bytes, "markup.toml")["tags"][from]["whitespace"].value_or(
                         std::string{}) == "collapse")
                tag.insert("whitespace", "collapse");
            tags.insert(to, std::move(tag));
        }
        auto updated = rewrite("markup.toml", bytes, "tags", old, name, root, warnings);
        auto next = Registry::read(updated);
        if (!next.error.isEmpty())
            throw next.error;
        if (bytes != updated || (definitions && bytes != originals.value("markup.toml").bytes))
            changes.insert("markup.toml", updated);
        if (renaming || kindChanged) {
            Catalog book(files);
            if (!book.hasStructure)
                throw QString("Repair structure.toml before changing a tag.");
            read("structure.toml");
            if (auto b = docs.find("structure.toml"); b && b->dirty())
                throw QString("Save structure.toml before changing a tag.");
            for (auto i = book.registered.cbegin(); i != book.registered.cend(); ++i)
                if (i->scene && inventory.value(i.key()).type != Entry::File)
                    throw i.key() + " · Missing scene";
            for (const auto &path : inventory.keys()) {
                if (!scene(path) || inventory[path].type == Entry::Directory)
                    continue;
                auto source = read(path);
                if (!book.registered.contains(path) && path != "dedication.txt" &&
                    !editableText(source))
                    continue;
                // A dirty scene may have already removed the final use. Publish
                // that edit with the registry so the saved project stays coherent.
                auto saved = originals.value(path).bytes;
                if (source != saved && (saved.contains("[" + old.toUtf8() + "]") ||
                                        saved.contains("[/" + old.toUtf8() + "]")))
                    changes.insert(path, source);
                if (restoresTag(docs.find(path), old.toUtf8()))
                    history << path;
                Projection p;
                QList<TagToken> tokens;
                if (!p.parse(source, registry, &tokens))
                    throw path + " · " + p.error;
                int line = 1, prior = 0;
                for (auto &token : tokens)
                    if (token.name == old && !token.closing) {
                        line +=
                            QByteArrayView(source).sliced(prior, token.offset - prior).count('\n');
                        prior = token.offset;
                        references.append({path, line, token.offset});
                    }
                if (renaming && !removing) {
                    auto changed = source;
                    for (auto it = tokens.crbegin(); it != tokens.crend(); ++it)
                        if (it->name == old)
                            changed.replace(it->offset, old.size(), name.toUtf8());
                    if (changed != source) {
                        if (!p.parse(changed, next))
                            throw path + " · " + p.error;
                        changes.insert(path, changed);
                    }
                }
            }
            if (!references.empty() && (removing || kindChanged))
                throw QString("Style is in use. Open a reference below to edit the source first.");
        }
        for (const auto &path : inventory.keys()) {
            if (!profile(path))
                continue;
            auto data = read(path);
            auto config = parse(data, path);
            if ((renaming || kindChanged) && data != originals.value(path).bytes)
                changes.insert(path, data);
            auto target = config["target"].value_or(std::string{});
            if ((target != "pdf" && target != "epub" && target != "odt") ||
                (config.contains("styles") && !config["styles"].is_table()))
                throw path + " · Check the target and styles table.";
            if (!config.contains("styles"))
                config.insert("styles", toml::table{});
            auto &entries = *config["styles"].as_table();
            for (auto &[key, val] : entries)
                if (!val.is_table() ||
                    (!registry.inlines.contains(QString::fromStdString(std::string(key.str()))) &&
                     !registry.blocks.contains(QString::fromStdString(std::string(key.str())))))
                    throw path + " · Check style definition " +
                        QString::fromStdString(std::string(key.str()));
            if (auto b = docs.find(path);
                (renaming || kindChanged) && b && (!b->undo.empty() || !b->redo.empty()))
                history << path;
            QString existing;
            if (!old.isEmpty() && entries.contains(from)) {
                existing = old;
                auto saved = *entries[from].as_table();
                if (kindChanged && !removing) {
                    for (auto &[k, v] : saved) {
                        bool block = k == "alignment" || k == "paragraph_indent" ||
                                     k == "margin_left" || k == "margin_right" ||
                                     k == "spacing_before" || k == "spacing_after" ||
                                     k == "line_height";
                        if ((!style.block && block) || (style.block && k == "baseline"))
                            throw path + " has properties incompatible with the new kind.";
                    }
                }
                entries.erase(from);
                if (!removing)
                    entries.insert(to, std::move(saved));
            } else if (!removing && definitions)
                entries.insert(to, toml::table{});
            else {
                if (!removing)
                    warnings << path + " · A definition is required before exporting this style.";
                continue;
            }
            auto output = rewrite(path, data, "styles", existing, name, config, warnings);
            if (output != data)
                changes.insert(path, output);
        }
        for (auto it = changes.cbegin(); it != changes.cend(); ++it)
            if (it->size() > limit)
                throw it.key() + " would exceed the editor size limit.";
        auto local = read(palettePath);
        auto palette = colors(local);
        auto previous = palette;
        palette.remove(old);
        if (style.opacity < 0 || style.opacity > 100)
            throw QString("Highlight opacity must be between 0 and 100 percent.");
        EditorHighlight display{style.color, style.opacity};
        const bool defaultIndent = !style.block;
        if (style.indent != defaultIndent)
            display.indent = style.indent;
        if (!removing && display != EditorHighlight{})
            palette.insert(name, display);
        if (previous != palette) {
            toml::table out;
            for (auto it = palette.cbegin(); it != palette.cend(); ++it) {
                const auto key = it.key().toStdString();
                if (!it->indent && it->opacity == EditorHighlight::defaultOpacity &&
                    it->color.isValid()) {
                    out.insert(key, it->color.name().toStdString());
                } else {
                    toml::table options{{"opacity", it->opacity}};
                    if (it->indent)
                        options.insert("indent", *it->indent);
                    if (it->color.isValid())
                        options.insert("color", it->color.name().toStdString());
                    out.insert(key, std::move(options));
                }
            }
            changes.insert(palettePath, format(out));
        }
        if (renaming || kindChanged)
            history << "markup.toml";
    } catch (const QString &why) {
        error = why;
    }
}
QString StylePlan::commit(const ProjectFiles &files, Documents &docs) const {
    if (!error.isEmpty())
        return error;
    if (files.scan().entries != inventory)
        return "Project changed. Review the changes again.";
    for (auto it = originals.cbegin(); it != originals.cend(); ++it) {
        auto b = docs.find(it.key());
        if ((b ? b->revision : 0) != revisions.value(it.key()) ||
            files.read(it.key(), limit) != it.value())
            return it.key() + " changed. Review again.";
    }
    auto paths = changes.keys();
    if (paths.removeOne(palettePath)) {
        auto problem = files.ensureStatsDirectory();
        if (!problem.isEmpty())
            return problem;
        paths << palettePath; // The only potentially new file is committed last.
    }
    auto written = originals;
    QStringList done;
    for (const auto &path : paths) {
        auto failure = files.write(path, changes[path], written[path]);
        if (!failure.isEmpty()) {
            QString message = path + " · " + failure;
            for (auto it = done.crbegin(); it != done.crend(); ++it) {
                auto why = files.write(*it, originals[*it].bytes, written[*it]);
                if (!why.isEmpty())
                    message += "\nRollback failed · " + *it + " · " + why;
                else if (auto b = docs.find(*it))
                    b->saved = written[*it];
            }
            return message;
        }
        done << path;
    }
    for (const auto &path : done)
        docs.acceptStyleWrite(path, written[path]);
    if (!history.empty())
        docs.clearStyleHistory(history);
    docs.refreshRegistry();
    return {};
}
} // namespace rustaaja
