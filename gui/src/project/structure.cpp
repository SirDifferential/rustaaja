#include "project/structure.h"
#include "project/documents.h"
#include "project/manifest.h"
#include "project/plan.h"
#include <QCollator>
#include <QSet>
#include <algorithm>
#include <sstream>
namespace rustaaja {
QString childPath(const QString &parent, const QString &name) {
    return parent.isEmpty() || parent == ProjectFiles::otherRoot ? name : parent + "/" + name;
}
QString parentPath(const QString &path) { return path.section('/', 0, -2); }
bool inside(const QString &path, const QString &base) {
    return path == base || path.startsWith(base + "/");
}
QString mapped(const QString &path, const QMap<QString, QString> &moves) {
    for (auto i = moves.cbegin(); i != moves.cend(); ++i)
        if (inside(path, i.key()))
            return i.value().isEmpty() ? QString() : i.value() + path.mid(i.key().size());
    return path;
}
TreeNames::TreeNames(const ProjectFiles &files) : source(files.read(path, 8388608)) {
    if (source.missing)
        return;
    error = "Cannot read " + path +
            ". Check the visual names and saved registrations before changing the tree.";
    if (!source.error.isEmpty() || !source.bytes.isValidUtf8())
        return;
    try {
        auto table = toml::parse(source.bytes.toStdString());
        if (table.contains("registrations")) {
            auto history = table.get_as<toml::table>("registrations");
            if (!history)
                return;
            for (auto &[key, value] : *history) {
                auto row = value.as_table();
                if (!row)
                    return;
                SavedRegistration r;
                auto pos = row->get_as<int64_t>("position");
                auto enabled = row->get_as<bool>("enabled");
                auto numbered = row->get_as<bool>("numbered");
                if (!pos || pos->get() < 0 || pos->get() > INT_MAX || !enabled || !numbered)
                    return;
                r.position = int(pos->get());
                r.enabled = enabled->get();
                r.numbered = numbered->get();
                auto read = [&](const char *name, std::optional<QString> &field) {
                    if (auto str = row->get_as<std::string>(name))
                        field = QString::fromStdString(str->get());
                };
                read("part", r.partTitle);
                read("chapter", r.chapterTitle);
                read("separator", r.separator);
                if (row->size() != size_t(3 + !!r.partTitle + !!r.chapterTitle + !!r.separator) ||
                    r.separator.has_value() == (r.partTitle || r.chapterTitle))
                    return;
                saved.insert(QString::fromStdString(std::string(key.str())), r);
            }
            table.erase("registrations");
        }
        QMap<QString, QString> loaded;
        for (auto &[key, value] : table) {
            if (!value.is_string())
                return;
            auto label = QString::fromStdString(value.as_string()->get());
            if (label.trimmed().isEmpty() || label.contains('\n') || label.contains('\r'))
                return;
            loaded.insert(QString::fromStdString(std::string(key.str())), label);
        }
        labels = loaded;
        error.clear();
    } catch (const toml::parse_error &) {
    }
}
Structure::Structure(const ProjectFiles &f)
    : files(f), manifest(f.read("structure.toml", 8388608)), book(f), names(f) {}
QStringList Structure::contents(QString root) const {
    QStringList out;
    for (auto i = book.disk.entries.cbegin(); i != book.disk.entries.cend(); ++i)
        if (inside(i.key(), root))
            out << i.key();
    return out;
}
namespace {
void require(bool ok, QString error) {
    if (!ok)
        throw error;
}
QString nameOf(const QString &p) { return p.section('/', -1); }
void validName(const QString &n) {
    require(ProjectFiles::component(n) && !n.trimmed().isEmpty() && n != ".git" &&
                n != ".rustaaja-gui" && !n.startsWith(".rustaaja-") && n.toUtf8().size() <= 255 &&
                std::none_of(n.begin(), n.end(),
                             [](QChar c) { return c.category() == QChar::Other_Control; }),
            "Invalid name. Use one file or directory name.");
}
QMap<QString, QString> remapNames(const TreeNames &names, const Inventory &disk, const Mutation &m,
                                  const MutationResult &result) {
    QMap<QString, QString> labels;
    for (auto it = names.labels.cbegin(); it != names.labels.cend(); ++it) {
        auto to = mapped(it.key(), result.moved);
        if (!to.isEmpty() && disk.entries.contains(it.key()))
            labels.insert(to, it.value());
    }
    for (auto it = result.moved.cbegin(); it != result.moved.cend(); ++it)
        if (!it.value().isEmpty() && !inside(it.key(), "assets") &&
            nameOf(it.key()) != nameOf(it.value()))
            labels.insert(it.value(), names.label(it.key()));
    if (m.visualName && !result.selected.isEmpty()) {
        auto to = result.selected.first();
        auto label = m.visualName->trimmed();
        if (label.isEmpty() || label == nameOf(to))
            labels.remove(to);
        else {
            require(label.isValidUtf16() && !label.contains('\n') && !label.contains('\r') &&
                        !label.contains(QChar::Null),
                    "Invalid visual name.");
            labels.insert(to, label);
        }
    }
    return labels;
}
QByteArray encodeNames(const QMap<QString, QString> &labels,
                       const QMap<QString, SavedRegistration> &saved) {
    toml::table out;
    for (auto it = labels.cbegin(); it != labels.cend(); ++it)
        out.insert(it.key().toStdString(), it.value().toStdString());
    toml::table history;
    for (auto i = saved.cbegin(); i != saved.cend(); ++i) {
        toml::table row{
            {"position", i->position}, {"enabled", i->enabled}, {"numbered", i->numbered}};
        if (i->partTitle)
            row.insert("part", i->partTitle->toStdString());
        if (i->chapterTitle)
            row.insert("chapter", i->chapterTitle->toStdString());
        if (i->separator)
            row.insert("separator", i->separator->toStdString());
        row.is_inline(true);
        history.insert(i.key().toStdString(), std::move(row));
    }
    if (!history.empty())
        out.insert("registrations", std::move(history));
    std::ostringstream stream;
    stream << toml::toml_formatter{out};
    auto bytes = QByteArray::fromStdString(stream.str());
    require(bytes.size() <= 8388608 && toml::parse(stream.str()) == out,
            "Cannot safely save visual names.");
    return bytes;
}
enum Kind { Generic, Part, Chapter, Back, Scene };
Kind kind(const Catalog &book, const QString &path) {
    if (!book.registered.contains(path))
        return Generic;
    if (book.registered[path].scene)
        return Scene;
    if (parentPath(path) == "manuscript")
        return Part;
    if (parentPath(path) == "backmatter")
        return Back;
    return Chapter;
}
Kind accepts(const Catalog &book, const QString &base) {
    if (base == "manuscript")
        return Part;
    if (base == "backmatter")
        return Back;
    auto k = kind(book, base);
    if (k == Part)
        return Chapter;
    if (k == Chapter || k == Back)
        return Scene;
    require(ProjectFiles::otherDestination(base) || inside(base, "assets"),
            "Choose a registered parent or a folder under Other files.");
    return Generic;
}
int indexOf(toml::array &array, const QString &path) {
    for (size_t i = 0; i < array.size(); ++i) {
        auto &v = array[i];
        auto name = v.as_table() ? (v.as_table()->contains("file") ? v.as_table()->get("file")
                                                                   : v.as_table()->get("directory"))
                                 : &v;
        if (name && name->as_string()->get() == nameOf(path).toStdString())
            return int(i);
    }
    throw QString("Registration changed at ") + path;
}
toml::array &children(toml::table &root, const QString &base) {
    auto owner = &root;
    auto key = "parts";
    if (base == "backmatter")
        key = "backmatter";
    else if (base != "manuscript") {
        auto &list = children(root, parentPath(base));
        owner = list[indexOf(list, base)].as_table();
        require(owner, "Invalid destination.");
        key = parentPath(base) == "manuscript" ? "chapters" : "scenes";
    }
    if (!owner->contains(key))
        owner->insert(key, toml::array{});
    return *owner->get_as<toml::array>(key);
}
toml::table &metadata(toml::array &a, int i) {
    if (a[i].is_string()) {
        toml::table table{{"file", a[i].as_string()->get()}};
        table.is_inline(true);
        a.replace(a.begin() + i, std::move(table));
    }
    return *a[i].as_table();
}
void properties(toml::table &t, Kind k, const Mutation &m) {
    if (k == Scene) {
        require(QStringList{"default", "none", "rule", "space", "image"}.contains(m.separator),
                "Invalid scene separator.");
        t.insert_or_assign("separator_after", m.separator.toStdString());
        return;
    }
    require(m.title.isValidUtf16() && !m.title.contains(QChar::Null), "Invalid title.");
    if (k == Chapter && m.title.isEmpty() && m.numbered)
        t.erase("title");
    else {
        require(!m.title.trimmed().isEmpty(), "A published title is required.");
        t.insert_or_assign("title", m.title.toStdString());
    }
    if (k == Chapter)
        t.insert_or_assign("numbered", m.numbered);
    if (k == Back)
        require(!m.numbered, "Back matter chapters are unnumbered.");
}
void append(toml::array &a, Kind k, const QString &name, const Mutation &m) {
    if (k == Scene) {
        require(name.endsWith(".txt"), "Scene names must end in .txt.");
        a.push_back(name.toStdString());
        if (m.separator != "default")
            properties(metadata(a, a.size() - 1), k, m);
        return;
    }
    toml::table t{{"directory", name.toStdString()}};
    properties(t, k, m);
    t.insert(k == Part ? "chapters" : "scenes", toml::array{});
    a.push_back(std::move(t));
}
// Save paths before remapping them, so split subtrees retain their own settings.
void remember(const Catalog &book, QMap<QString, SavedRegistration> &saved, const QString &path,
              int position = 0) {
    auto reg = book.registered.constFind(path);
    if (reg == book.registered.cend())
        return;
    auto &r = saved[path];
    r.enabled = reg->enabled;
    r.position = position;
    if (reg->scene) {
        r.separator = reg->separator;
        return;
    }
    if (kind(book, path) == Part)
        r.partTitle = reg->title;
    else {
        r.chapterTitle = reg->title;
        r.numbered = reg->numbered;
    }
    int index = 0;
    for (const auto &child : book.disk.children.value(path))
        remember(book, saved, child, index++);
}

struct Registrar {
    const ProjectFiles &files;
    const Inventory &disk;
    QMap<QString, SavedRegistration> &saved;
    QCollator natural{QLocale(QLocale::English)};

    void add(toml::array &list, Kind role, const QString &path, const QString &name,
             const Mutation *request = nullptr) const {
        auto r = saved.value(path);
        Mutation settings(Action::Move);
        if (request) {
            auto folder = request->folders.value(path, {request->title, request->numbered});
            settings.title = folder.title;
            settings.numbered = folder.numbered;
        } else {
            settings.numbered = role == Chapter;
        }
        if (role == Scene) {
            auto src = files.read(path, 8388608);
            require(src.error.isEmpty() && !src.missing && editableText(src.bytes),
                    "Cannot register " + path + " as a UTF-8 scene.");
            settings.separator = r.separator.value_or(request ? request->separator : "default");
        } else if (role == Part) {
            settings.title = r.partTitle.value_or(settings.title);
            if (settings.title.isEmpty() && r.chapterTitle)
                settings.title = *r.chapterTitle;
        } else if (role == Back) {
            if (r.chapterTitle && !r.chapterTitle->isEmpty())
                settings.title = *r.chapterTitle;
            settings.numbered = false;
        } else if (r.chapterTitle) {
            settings.title = *r.chapterTitle;
            settings.numbered = r.numbered;
        } else if (r.partTitle) {
            settings.title = *r.partTitle;
            settings.numbered = true;
        }
        append(list, role, name, settings);
        if (!r.enabled)
            metadata(list, int(list.size() - 1)).insert("enabled", false);
        // The manifest owns active settings. Keep only a different role's history.
        if (role == Part)
            r.partTitle.reset();
        else if (role != Scene)
            r.chapterTitle.reset();
        if (r.partTitle || r.chapterTitle)
            saved.insert(path, r);
        else
            saved.remove(path);
        if (role == Scene)
            return;

        auto &children =
            *list.back().as_table()->get_as<toml::array>(role == Part ? "chapters" : "scenes");
        auto paths = disk.children.value(path);
        auto rank = [&](const QString &child) {
            auto found = saved.constFind(child);
            return found == saved.cend() ? INT_MAX : found->position;
        };
        std::stable_sort(paths.begin(), paths.end(), [&](const QString &a, const QString &b) {
            if (rank(a) != rank(b))
                return rank(a) < rank(b);
            return natural.compare(a, b) < 0;
        });
        for (const auto &child : paths) {
            auto type = disk.entries.value(child).type;
            if (role == Part && type == Entry::Directory)
                add(children, Chapter, child, nameOf(child));
            else if (role != Part && type == Entry::File && child.endsWith(".txt"))
                add(children, Scene, child, nameOf(child));
        }
    }
};

bool references(const toml::node &node, const std::string &path) {
    if (node.is_string())
        return node.as_string()->get().find(path) != std::string::npos;
    if (auto a = node.as_array())
        for (auto &n : *a)
            if (references(n, path))
                return true;
    if (auto t = node.as_table())
        for (auto &[key, value] : *t)
            if (key.str().find(path) != std::string_view::npos || references(value, path))
                return true;
    return false;
}
void checkAsset(const ProjectFiles &files, const Inventory &disk, const QString &path) {
    for (auto i = disk.entries.cbegin(); i != disk.entries.cend(); ++i) {
        auto p = i.key();
        bool config = p.endsWith(".toml") && !ProjectFiles::otherFile(p) && !inside(p, "assets");
        bool prose = p == "dedication.txt" ||
                     ((inside(p, "manuscript") || inside(p, "backmatter")) && p.endsWith(".txt"));
        if ((!config && !prose) || i->type == Entry::Directory)
            continue;
        auto src = files.read(p, 8388608);
        require(src.error.isEmpty() && !src.missing && src.bytes.isValidUtf8(),
                "Cannot check references in " + p);
        bool match = config ? references(toml::parse(src.bytes.toStdString()), path.toStdString())
                            : src.bytes.contains(path.toUtf8());
        require(!match, "Asset may be referenced in " + p + ". Update the reference first.");
    }
}
} // namespace
MutationResult Structure::apply(const Mutation &m) const {
    MutationResult result;
    FilePlan plan(files, book.disk);
    try {
        const auto &entries = book.disk.entries;
        require(book.hasStructure && !book.unsupported && book.errors.empty(),
                "Repair the project configuration before changing the structure.");
        require(book.disk.warnings.empty(), "Cannot verify the complete project inventory.");
        require(files.read("structure.toml", 8388608) == manifest,
                "The manifest changed. Review it and retry.");
        const auto original = toml::parse(manifest.bytes.toStdString());
        auto tree = original;
        auto paths = m.paths;
        paths.removeDuplicates();
        const auto op = m.action;
        bool creating = op == Action::Part || op == Action::Chapter || op == Action::Scene ||
                        op == Action::Folder || op == Action::Text;
        if (creating)
            paths.clear();
        else
            require(!paths.empty(), "Select an item first.");
        Registry registry;
        if (op == Action::Remove) {
            registry = Registry::read(files.read("markup.toml", 8388608).bytes);
            require(m.confirmed, "Deletion requires confirmation.");
            auto all = paths;
            paths.removeIf([&](auto &path) {
                return std::any_of(all.cbegin(), all.cend(),
                                   [&](auto &p) { return p != path && inside(path, p); });
            });
        }
        auto first = paths.value(0);
        auto base = parentPath(first);
        auto k = kind(book, first);
        if (op == Action::Move) {
            auto order = book.disk.children.value(base);
            std::sort(paths.begin(), paths.end(),
                      [&](auto &a, auto &b) { return order.indexOf(a) < order.indexOf(b); });
        }
        QSet<QString> reserved;
        QSet<QString> occupied;
        for (auto i = entries.cbegin(); i != entries.cend(); ++i)
            occupied.insert(i.key().toCaseFolded());
        auto reservedRoot = [](const QString &to) {
            return !to.contains('/') && !ProjectFiles::otherFile(to.toCaseFolded());
        };
        auto reserve = [&](QString to, bool managedRoot = false) {
            require(managedRoot || !reservedRoot(to), "Reserved project name " + to);
            validName(nameOf(to));
            auto folded = to.toCaseFolded();
            require(!reserved.contains(folded), "Duplicate destination " + to);
            require(!occupied.contains(folded), "Destination already exists at " + to);
            require(!book.registered.contains(to), "Already registered at " + to);
            reserved.insert(folded);
        };
        auto ensureParent = [&](const QString &parent) {
            if (parent == ProjectFiles::otherRoot)
                return;
            if (!entries.contains(parent) &&
                QStringList{"manuscript", "backmatter"}.contains(parent)) {
                reserve(parent, true);
                plan.create(parent, true);
            } else
                require(entries.value(parent).type == Entry::Directory,
                        "Missing or unsafe folder " + parent);
        };
        auto dest = (creating || op == Action::Move) ? accepts(book, m.parent) : Generic;
        toml::array incoming;
        auto saved = names.saved;
        Registrar registrar{files, book.disk, saved};
        registrar.natural.setNumericMode(true);
        if (creating) {
            require((op == Action::Part && dest == Part) ||
                        (op == Action::Chapter && (dest == Chapter || dest == Back)) ||
                        (op == Action::Scene && dest == Scene) ||
                        ((op == Action::Folder || op == Action::Text) &&
                         ProjectFiles::otherDestination(m.parent)),
                    "Invalid parent for this item.");
            validName(m.name);
            auto to = childPath(m.parent, m.name);
            ensureParent(m.parent);
            reserve(to);
            plan.create(to, op != Action::Text && op != Action::Scene);
            if (dest != Generic)
                append(incoming, dest, m.name, m);
            result.selected << to;
        }
        if (op == Action::Move)
            ensureParent(m.parent);
        for (auto path : paths) {
            auto item = entries.value(path);
            auto type = kind(book, path);
            bool asset = path.startsWith("assets/");
            bool generic = ProjectFiles::otherFile(path) || asset;
            bool extra = type == Generic &&
                         (path.startsWith("manuscript/") || path.startsWith("backmatter/"));
            require(item.type == Entry::Directory || item.type == Entry::File,
                    "Missing or blocked item " + path);
            require(type != Generic || generic || extra, "This project item is protected.");
            if (op != Action::Remove)
                require(parentPath(path) == base && type == k, "Select siblings of the same kind.");
            if (type != Generic)
                require((type == Scene) == (item.type == Entry::File),
                        "Incorrect registered type at " + path);
            if (op == Action::Enable || op == Action::Disable || op == Action::Properties) {
                require(type != Generic, "Select a registered item.");
                auto &a = children(tree, base);
                auto &t = metadata(a, indexOf(a, path));
                if (op == Action::Properties) {
                    require(paths.size() == 1, "Change one item's properties at a time.");
                    properties(t, type, m);
                } else
                    t.insert_or_assign("enabled", op == Action::Enable);
                result.selected << path;
                continue;
            }
            require(op == Action::Remove || op == Action::Move || op == Action::Rename,
                    "Invalid operation.");
            for (auto &p : book.disk.protectedPaths)
                require(!inside(p, path), "Protected metadata under " + path);
            for (auto &p : contents(path))
                require(entries.value(p).type != Entry::Blocked, "Unsafe descendant " + p);
            if (asset && !(op == Action::Rename && m.name == nameOf(path)))
                checkAsset(files, book.disk, path);
            if (op == Action::Remove) {
                if (type != Generic) {
                    auto &a = children(tree, parentPath(path));
                    a.erase(a.begin() + indexOf(a, path));
                    for (auto &p : contents(path))
                        if (book.registered.value(p).scene) {
                            auto data = files.read(p, 8388608);
                            if (data.error.isEmpty() && data.bytes.isValidUtf8()) {
                                auto n = proseWords(data.bytes, registry);
                                if (n < 0)
                                    result.countUnknown = true;
                                else
                                    result.deletedWords += n;
                            } else
                                result.countUnknown = true;
                        }
                }
                plan.remove(path);
                result.moved[path] = {};
                continue;
            }
            if (op == Action::Rename) {
                require(paths.size() == 1, "Rename one item at a time.");
                validName(m.name);
                auto to = childPath(base, m.name);
                if (path == to) {
                    result.selected << path;
                    continue;
                }
                reserve(to);
                if (type != Generic) {
                    auto &a = children(tree, base);
                    int i = indexOf(a, path);
                    if (a[i].is_string())
                        a.replace(a.begin() + i, m.name.toStdString());
                    else
                        a[i].as_table()->insert_or_assign(type == Scene ? "file" : "directory",
                                                          m.name.toStdString());
                }
                plan.move(path, to);
                result.moved[path] = to;
                result.selected << to;
                continue;
            }
            auto to = childPath(m.parent, nameOf(path));
            const bool sameParent =
                base.isEmpty() ? m.parent == ProjectFiles::otherRoot : base == m.parent;
            require(!inside(m.parent, path), "Cannot move an item inside itself.");
            if (!asset && !sameParent) {
                auto name = nameOf(path);
                int dot = item.type == Entry::File ? name.lastIndexOf('.') : -1;
                if (dot <= 0)
                    dot = name.size();
                int suffix = 2;
                while (reservedRoot(to) || occupied.contains(to.toCaseFolded()) ||
                       reserved.contains(to.toCaseFolded()) || book.registered.contains(to))
                    to = childPath(m.parent, name.left(dot) + "-" + QString::number(suffix++) +
                                                 name.mid(dot));
            }
            if (type == Generic) {
                require(asset == inside(m.parent, "assets"), "Assets can only move within assets.");
                require((item.type == Entry::File) == (entries.value(first).type == Entry::File),
                        "Select one kind of item.");
                if (dest != Generic) {
                    require(m.confirmed, "Registration requires confirmation.");
                    require((dest == Scene) == (item.type == Entry::File),
                            dest == Scene ? "A chapter accepts only .txt scene files."
                                          : "Drop a scene file onto a chapter.");
                    registrar.add(incoming, dest, path, nameOf(to), &m);
                } else
                    require(!sameParent, "This item is already there.");
            } else {
                auto &a = children(tree, base);
                int i = indexOf(a, path);
                if (dest == Generic) {
                    require(ProjectFiles::otherDestination(m.parent), "Incompatible destination.");
                    remember(book, saved, path);
                } else if ((type == Part && dest == Chapter) || (type == Chapter && dest == Part)) {
                    const auto *registered =
                        a[i].as_table()->get_as<toml::array>(type == Part ? "chapters" : "scenes");
                    require(!registered || registered->empty(),
                            type == Part ? "Move the registered chapters out of this part before "
                                           "converting it to a chapter."
                                         : "Move the registered scenes out of this chapter before "
                                           "converting it to a part.");
                    remember(book, saved, path);
                    registrar.add(incoming, dest, path, nameOf(to), &m);
                } else {
                    require(type != Scene || dest == Scene,
                            "Move scenes into a chapter or Other files.");
                    require(dest != Scene || type == Scene,
                            "A chapter cannot contain another folder.");
                    require(type == dest || ((type == Chapter || type == Back) &&
                                             (dest == Chapter || dest == Back) && m.confirmed),
                            "Incompatible destination.");
                    if (dest == Back)
                        require(!book.registered[path].title.isEmpty() &&
                                    !book.registered[path].numbered,
                                "Back matter needs a named, unnumbered chapter.");
                    if (nameOf(path) != nameOf(to)) {
                        if (a[i].is_string())
                            incoming.push_back(nameOf(to).toStdString());
                        else {
                            auto copy = *a[i].as_table();
                            copy.insert_or_assign(type == Scene ? "file" : "directory",
                                                  nameOf(to).toStdString());
                            incoming.push_back(std::move(copy));
                        }
                    } else
                        incoming.push_back(a[i]);
                }
                a.erase(a.begin() + i);
            }
            if (path != to) {
                reserve(to);
                plan.move(path, to);
                result.moved[path] = to;
            }
            result.selected << to;
        }
        if (!incoming.empty()) {
            auto &a = children(tree, m.parent);
            require(m.before.isEmpty() || parentPath(m.before) == m.parent,
                    "Invalid insertion point.");
            int pos = m.before.isEmpty() ? int(a.size()) : indexOf(a, m.before);
            for (auto &node : incoming)
                a.insert(a.begin() + pos++, node);
        }
        auto candidate = op == Action::Rename && result.moved.isEmpty()
                             ? manifest.bytes
                             : renderManifest(manifest.bytes, original, tree, result.moved);
        auto issue = Catalog::validateStructure(candidate);
        require(issue.isEmpty(), issue);
        result.manifestChanged = candidate != manifest.bytes;
        bool writeNames = false;
        QByteArray encoded;
        if (!result.moved.isEmpty() || m.visualName || creating || saved != names.saved) {
            require(names.error.isEmpty(), names.error);
            require(files.read(TreeNames::path, 8388608) == names.source,
                    "Tree metadata changed. Refresh the tree and retry.");
            auto labels = remapNames(names, book.disk, m, result);
            QMap<QString, SavedRegistration> remapped;
            for (auto it = saved.cbegin(); it != saved.cend(); ++it) {
                auto to = mapped(it.key(), result.moved);
                if (!to.isEmpty() && entries.contains(it.key()))
                    remapped.insert(to, it.value());
            }
            writeNames = labels != names.labels || remapped != names.saved;
            if (writeNames) {
                encoded = encodeNames(labels, remapped);
                auto problem = files.ensureStatsDirectory();
                require(problem.isEmpty(), problem);
            }
        }
        auto error = plan.execute();
        auto expected = manifest;
        if (error.isEmpty() && result.manifestChanged)
            error = files.write("structure.toml", candidate, expected);
        QString undo;
        if (error.isEmpty() && writeNames) {
            auto prior = names.source;
            error = files.write(TreeNames::path, encoded, prior);
            if (!error.isEmpty() && result.manifestChanged)
                undo = files.write("structure.toml", manifest.bytes, expected);
        }
        if (!error.isEmpty()) {
            undo += plan.rollback();
            result.error = error;
            if (!undo.isEmpty()) {
                result.unsafe = true;
                result.error +=
                    "\nCould not roll back. Inspect these paths before continuing.\n" + undo;
            }
            return result;
        }
        result.committed = true;
        result.error = plan.finish();
        result.unsafe = !result.error.isEmpty();
    } catch (const QString &error) {
        result.error = error;
    } catch (const toml::parse_error &) {
        result.error = "Could not safely parse project metadata.";
    }
    return result;
}
} // namespace rustaaja
