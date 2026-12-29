#include "app/browser.h"
#include "app/wordcount.h"
#include "spelling/live.h"
#include "spelling/worker.h"
#include <QApplication>
#include <QCryptographicHash>
#include <QDrag>
#include <QDropEvent>
#include <QFutureWatcher>
#include <QHeaderView>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMimeData>
#include <QScrollBar>
#include <QSettings>
#include <QStyledItemDelegate>
#include <QTimer>
#include <QVBoxLayout>
#include <QtConcurrentRun>

namespace rustaaja {
namespace {
// Edit the visual name without including the status line.
class VisualNameDelegate final : public QStyledItemDelegate {
    Browser &browser;

  public:
    explicit VisualNameDelegate(Browser &owner) : QStyledItemDelegate(&owner), browser(owner) {}
    QWidget *createEditor(QWidget *parent, const QStyleOptionViewItem &,
                          const QModelIndex &) const override {
        auto field = new QLineEdit(parent);
        field->setStyleSheet("QLineEdit { padding: 1px 2px; }");
        return field;
    }
    void updateEditorGeometry(QWidget *editor, const QStyleOptionViewItem &option,
                              const QModelIndex &) const override {
        // Use the row's vertical padding too. Leave the status line below the name visible.
        auto rect = option.rect.adjusted(2, 1, -2, -1);
        rect.setHeight(qMin(rect.height(), editor->sizeHint().height() + 2));
        editor->setGeometry(rect);
    }
    void setEditorData(QWidget *editor, const QModelIndex &index) const override {
        auto field = qobject_cast<QLineEdit *>(editor);
        field->setText(index.data(Browser::VisualName).toString());
        field->selectAll();
    }
    void setModelData(QWidget *editor, QAbstractItemModel *,
                      const QModelIndex &index) const override {
        auto path = index.data(Browser::Path).toString();
        auto name = qobject_cast<QLineEdit *>(editor)->text();
        if (name == index.data(Browser::VisualName).toString())
            return;
        Mutation rename(Action::Rename, {path});
        rename.name = path.section('/', -1);
        rename.visualName = name;
        // Let Qt close its editor before a successful rename resets the model.
        QTimer::singleShot(0, &browser, [this, rename, item = QPersistentModelIndex(index)] {
            if (item.isValid() && browser.onMutation)
                browser.onMutation(rename);
        });
    }
};
class ProjectTree final : public QTreeView {
    Browser &browser;
    QStringList dragged;

  public:
    explicit ProjectTree(Browser &owner) : browser(owner) {
        setDragDropMode(InternalMove);
        setDefaultDropAction(Qt::MoveAction);
        setDropIndicatorShown(true);
    }

  protected:
    void startDrag(Qt::DropActions) override {
        dragged = browser.selection();
        auto drag = new QDrag(this);
        drag->setMimeData(model()->mimeData(selectionModel()->selectedRows()));
        drag->exec(Qt::MoveAction);
        dragged.clear();
    }
    void reset() override {
        dragged.clear();
        QTreeView::reset();
    }
    void dropEvent(QDropEvent *event) override {
        auto target = indexAt(event->position().toPoint());
        if (event->source() != this || !target.isValid() || dragged.isEmpty()) {
            event->ignore();
            return;
        }
        Mutation request(Action::Move, dragged);
        auto position = dropIndicatorPosition();
        if (position == OnItem && target.data(Browser::Kind).toInt() == Entry::Directory)
            request.parent = target.data(Browser::Path).toString();
        else
            request = browser.dropBetween(dragged, target, position == BelowItem);
        if (request.parent.isEmpty()) {
            event->ignore();
            return;
        }
        event->setDropAction(Qt::MoveAction);
        event->accept();
        QTimer::singleShot(0, this, [this, request] {
            if (browser.onMutation)
                browser.onMutation(request);
        });
    }
};
QString rootLabel(const QString &path) {
    static const QMap<QString, QString> names = {{"manuscript", "Manuscript"},
                                                 {"backmatter", "Back matter"},
                                                 {"assets", "Assets"},
                                                 {ProjectFiles::otherRoot, "Other files"},
                                                 {"export-profiles", "Export profiles"},
                                                 {"dedication.txt", "Dedication · dedication.txt"}};
    return names.value(path, path);
}
} // namespace
Browser::Browser(const QString &root, Preview *viewer, bool created)
    : files(root), preview(viewer), spelling(files), clock(files),
      documents(files, clock.dailyWords()) {
    preview->source->setSpellingProject(&spelling);
    connect(preview->source, &RawEdit::spellingNavigationRequested, this,
            [this](bool forward, bool acrossFiles) {
                cancelSpellingScan();
                if (acrossFiles)
                    stepSpellingFile(forward);
            });
    connect(preview->source, &RawEdit::modeChanged, this, &Browser::cancelSpellingScan);
    connect(preview->source, &RawEdit::edited, this, &Browser::cancelSpellingScan);
    connect(preview->source, &QTextEdit::cursorPositionChanged, this, &Browser::cancelSpellingScan);
    connect(preview->source, &QTextEdit::selectionChanged, this, &Browser::cancelSpellingScan);
    connect(&spelling, &ProjectDictionary::changed, this, &Browser::cancelSpellingScan);
    key = "browser/" +
          QString::fromLatin1(
              QCryptographicHash::hash(root.toUtf8(), QCryptographicHash::Sha256).toHex());
    setMinimumWidth(192);
    auto layout = new QVBoxLayout(this);
    layout->setContentsMargins(10, 12, 10, 8);
    layout->setSpacing(8);
    title = new QLabel;
    title->setObjectName("section");
    title->setTextFormat(Qt::PlainText);
    title->setWordWrap(true);
    title->setMargin(5);
    auto font = title->font();
    font.setBold(true);
    font.setPointSize(13);
    title->setFont(font);
    layout->addWidget(title);
    warning = new QLabel;
    warning->setTextFormat(Qt::PlainText);
    warning->setWordWrap(true);
    warning->setObjectName("warning");
    warning->setMaximumHeight(warning->fontMetrics().height() * 4);
    layout->addWidget(warning);
    tree = new ProjectTree(*this);
    tree->setObjectName("projectTree");
    tree->setModel(&model);
    tree->setHeaderHidden(true);
    tree->header()->setSectionResizeMode(QHeaderView::Stretch);
    tree->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    tree->setSelectionMode(QAbstractItemView::ExtendedSelection);
    tree->setItemDelegate(new VisualNameDelegate(*this));
    tree->setEditTriggers(QAbstractItemView::SelectedClicked);
    tree->setIndentation(14);
    tree->setFrameShape(QFrame::NoFrame);
    tree->setStyleSheet("QTreeView {background:transparent;} QTreeView::item {padding:5px 2px;}");
    tree->setAccessibleName("Project files");
    layout->addWidget(tree, 1);
    selectedWords = new QLabel;
    selectedWords->setObjectName("activeWords");
    selectedWords->hide();
    layout->addWidget(selectedWords);
    connect(tree->selectionModel(), &QItemSelectionModel::selectionChanged, this,
            [this] { QTimer::singleShot(0, this, &Browser::updateSelectionCount); });
    connect(tree, &QTreeView::clicked, this, [this](const QModelIndex &index) {
        if (!(QApplication::keyboardModifiers() & (Qt::ControlModifier | Qt::ShiftModifier)))
            open(index);
    });
    connect(tree, &QTreeView::activated, this, [this](const QModelIndex &index) {
        if (tree->selectionModel()->selectedRows().size() == 1 &&
            !(QApplication::keyboardModifiers() & (Qt::ControlModifier | Qt::ShiftModifier)))
            open(index);
    });
    reload(!created);
}
void Browser::applyTheme(const Theme &value) {
    theme = value;
    for (auto row : std::as_const(items))
        colorRow(row);
}
void Browser::colorRow(QStandardItem *row) const {
    const auto state = row->data(Diagnostic).toInt();
    const auto status = row->data(Status).toString();
    if (state == Error || state == Warning || state == Passed)
        row->setForeground(state == Error     ? theme.error
                           : state == Warning ? theme.warning
                                              : theme.success);
    else if (!status.isEmpty() && status != "Active") {
        const bool dim =
            status == "Disabled" || status == "Inherited disabled" || status == "Unregistered";
        row->setForeground(dim ? theme.dim : theme.warning);
    } else if (row->data(HasProperties).toBool() && !row->data(IsScene).toBool())
        row->setForeground(parentPath(row->data(Path).toString()) == "manuscript" ? theme.part
                                                                                  : theme.chapter);
    else
        row->setData({}, Qt::ForegroundRole);
}
void Browser::populate(const Catalog &book, const QString &parent, QStandardItem *item) {
    for (const auto &path : book.disk.children.value(parent)) {
        auto entry = book.disk.entries.value(path);
        if (path == ProjectFiles::otherRoot)
            entry.type = Entry::Directory;
        auto reg = book.registered.value(path);
        // Keep tree order, including disabled scenes and collapsed chapters.
        if (entry.type == Entry::File && path.endsWith(".txt", Qt::CaseInsensitive) &&
            (path == "dedication.txt" || (known && reg.scene)))
            spellingFiles.append(path);
        const auto visual = parent.isEmpty() ? rootLabel(path) : names.label(path);
        QString label = visual;
        QString status;
        const bool managed = path.startsWith("manuscript/") || path.startsWith("backmatter/");
        if (book.registered.contains(path)) {
            status = !reg.enabled ? "Disabled" : !reg.active ? "Inherited disabled" : "Active";
            if ((entry.type == Entry::File && !reg.scene) ||
                (entry.type == Entry::Directory && reg.scene))
                status = "Wrong type";
        } else if (managed)
            status = "Unregistered";
        if (managed && !book.hasStructure)
            status = "Unverified";
        if (entry.type == Entry::Blocked)
            status = "Blocked";
        if (entry.type == Entry::Missing)
            status = "Missing";
        if (book.errors.contains(path))
            status = "Check source";
        if (!status.isEmpty() && status != "Active")
            label += "\n" + status;
        auto row = new QStandardItem(label);
        row->setEditable(!locked && (entry.type == Entry::File || entry.type == Entry::Directory) &&
                         (managed || ProjectFiles::otherFile(path) || path.startsWith("assets/")));
        row->setData(path, Path);
        row->setData(visual, VisualName);
        row->setData(status, Status);
        row->setData(reg.heading, Heading);
        row->setData(int(entry.type), Kind);
        row->setData(book.registered.contains(path), HasProperties);
        QString tip = path == ProjectFiles::otherRoot ? files.path() : path;
        if (book.registered.contains(path)) {
            const bool part = parent == "manuscript";
            QString role = reg.scene                ? "Scene"
                           : part                   ? "Part"
                           : parent == "backmatter" ? "Back matter chapter"
                                                    : "Chapter";
            tip.prepend(role + " — ");
            row->setData(role, Qt::AccessibleDescriptionRole);
            row->setData(reg.scene, IsScene);
        }
        if (!reg.heading.isEmpty())
            tip.prepend(reg.heading + "\n");
        if (!status.isEmpty())
            tip += "\n" + status;
        if (book.errors.contains(path))
            tip += "\n" + book.errors.value(path);
        row->setToolTip(tip.toHtmlEscaped());
        if (parent.isEmpty()) {
            auto font = tree->font();
            font.setBold(true);
            row->setFont(font);
        }
        colorRow(row);
        row->setData(row->toolTip(), OriginalTip);
        item->appendRow(row);
        items.insert(path, row);
        populate(book, path, row);
    }
}
void Browser::open(const QModelIndex &index) {
    auto path = index.data(Path).toString();
    auto entry = inventory.entries.value(path);
    auto pending = documents.find(path);
    if (index.data(Kind).toInt() == Entry::Directory && !(pending && pending->dirty()))
        return;
    if (current == "markup.toml") {
        auto prior = documents.registry;
        documents.refreshRegistry();
        if (prior != documents.registry)
            cached.clear();
    }
    current = path;
    bool scene = (known && lastRegistered.value(path).scene) || path == "dedication.txt";
    bool allowed = path == "book.toml" || path == "structure.toml" || path == "markup.toml" ||
                   (path.startsWith("export-profiles/") && path.endsWith(".toml")) ||
                   ProjectFiles::otherFile(path) || scene ||
                   ((path.startsWith("manuscript/") || path.startsWith("backmatter/")) &&
                    path.endsWith(".txt"));
    preview->showFile(files, path, entry, &documents, scene, locked || !allowed);
}
namespace {
struct SpellingMatch {
    QString path, text;
    int start, end;
};

// Keep skipped files out of the editor and its document cache. Only dirty
// buffers need a snapshot. All other reads use the normal project path checks.
struct SpellingSearch {
    QString root;
    QStringList paths;
    QMap<QString, QByteArray> dirty;
    Registry registry;
    SpellingOptions options;
    QSet<QString> ignored;
    bool forward;

    void operator()(QPromise<SpellingMatch> &result) const {
        ProjectFiles disk(root);
        SpellingWorker worker;
        worker.selection = options;
        for (const auto &path : paths) {
            if (result.isCanceled())
                return;
            QByteArray bytes;
            if (dirty.contains(path))
                bytes = dirty.value(path);
            else {
                auto source = disk.read(path, 8 * 1024 * 1024);
                if (source.missing || !source.error.isEmpty())
                    continue;
                bytes = source.bytes;
            }
            Projection map;
            if (bytes.isEmpty() || !editableText(bytes) || !map.parse(bytes, registry))
                continue;
            const auto errors = worker.check({{map.text, 0}});
            if (!worker.error.isEmpty())
                return;
            for (qsizetype i = 0; i < errors.size(); ++i) {
                const auto [start, end] = errors.at(forward ? i : errors.size() - i - 1);
                if (!options.accepts(map.text.mid(start, end - start), ignored)) {
                    result.addResult(SpellingMatch{path, map.text, start, end});
                    return;
                }
            }
        }
    }
};
} // namespace

void Browser::cancelSpellingScan() {
    if (spellingScan) {
        spellingScan->cancel();
        spellingScan = nullptr;
    }
}

void Browser::stepSpellingFile(bool forward) {
    const auto at = spellingFiles.indexOf(preview->source->filename());
    const auto count = spellingFiles.size();
    if (at < 0 || count < 2)
        return;
    SpellingSearch search{
        files.path(), {}, {}, documents.registry, spelling.options(), spelling.ignoredWords(),
        forward};
    for (qsizetype i = 1; i < count; ++i) {
        const auto &path = spellingFiles.at((at + (forward ? i : count - i)) % count);
        search.paths.append(path);
        if (auto b = documents.find(path); b && b->dirty())
            search.dirty.insert(path, b->bytes);
    }
    auto task = new QFutureWatcher<SpellingMatch>(this);
    task->setObjectName("spellingScan");
    spellingScan = task;
    connect(this, &QObject::destroyed, task, &QFutureWatcherBase::cancel);
    connect(task, &QFutureWatcherBase::finished, this, [this, task] {
        task->deleteLater();
        if (spellingScan != task)
            return;
        spellingScan = nullptr;
        if (!task->future().resultCount())
            return;
        const auto match = task->result();
        auto editor = preview->source;
        if (!reveal(match.path) || !editor->isFormatted() || editor->view().text != match.text)
            return;
        auto cursor = editor->textCursor();
        cursor.setPosition(match.start);
        cursor.setPosition(match.end, QTextCursor::KeepAnchor);
        editor->setTextCursor(cursor);
        editor->ensureCursorVisible();
        editor->setFocus();
    });
    task->setFuture(QtConcurrent::run(&LiveSpelling::pool(), std::move(search)));
}
void Browser::save() const {
    QSettings store;
    store.beginGroup(key);
    QStringList expanded, selected;
    for (auto i = items.cbegin(); i != items.cend(); ++i)
        if (tree->isExpanded(i.value()->index()))
            expanded << i.key();
    for (auto index : tree->selectionModel()->selectedRows())
        selected << index.data(Path).toString();
    store.setValue("expanded", expanded);
    store.setValue("selected", selected);
    store.setValue("cursor", tree->currentIndex().data(Path).toString());
    store.setValue("file", current);
    store.setValue("scroll", tree->verticalScrollBar()->value());
}
void Browser::reload(bool restoreView) {
    auto prior = documents.registry;
    documents.refreshRegistry();
    if (prior != documents.registry)
        cached.clear();
    if (!items.isEmpty())
        save();
    Catalog book(files);
    names = TreeNames(files);
    known = book.hasStructure;
    locked = book.unsupported;
    spelling.locked = locked;
    // Keep headings and relative order for surviving paths during a broken
    // manifest edit. Never infer current enabled state from the old snapshot.
    if (book.hasStructure) {
        lastRegistered = book.registered;
        lastOrder = book.disk.children;
    } else if (!lastRegistered.isEmpty()) {
        book.registered = lastRegistered;
        for (auto it = book.disk.children.begin(); it != book.disk.children.end(); ++it) {
            if (!it.key().startsWith("manuscript") && !it.key().startsWith("backmatter"))
                continue;
            QStringList order;
            for (auto &path : lastOrder.value(it.key()))
                if (lastRegistered.contains(path) && book.disk.entries.contains(path))
                    order << path;
            for (auto &path : std::as_const(it.value()))
                if (!lastRegistered.contains(path))
                    order << path;
            it.value() = order;
        }
    }
    title->setText(book.title.isEmpty() ? "Project files" : book.title);
    QStringList issues = book.disk.warnings;
    if (!names.error.isEmpty())
        issues << names.error;
    for (auto i = book.errors.cbegin(); i != book.errors.cend(); ++i)
        issues << i.key() + " · " + i.value();
    warning->setVisible(!issues.isEmpty());
    warning->setText(issues.value(0));
    warning->setToolTip(issues.join("\n").toHtmlEscaped());
    items.clear();
    spellingFiles.clear();
    model.clear();
    // Group loose root entries only in the view. Keep their real paths for I/O.
    auto &roots = book.disk.children[""];
    QStringList other;
    for (const auto &path : std::as_const(roots))
        if (ProjectFiles::otherFile(path))
            other << path;
    roots.removeIf(ProjectFiles::otherFile);
    int at = 0;
    while (at < roots.size() && (roots[at] == "dedication.txt" || roots[at] == "manuscript" ||
                                 roots[at] == "backmatter"))
        ++at;
    roots.insert(at, ProjectFiles::otherRoot);
    book.disk.children.insert(ProjectFiles::otherRoot, other);
    populate(book, "", model.invisibleRootItem());
    inventory = std::move(book.disk);
    for (const auto &name : documents.dirty()) {
        if (items.contains(name))
            continue;
        auto row = new QStandardItem("Unsaved · " + name);
        row->setData(name, Path);
        row->setEditable(false);
        model.appendRow(row);
        items.insert(name, row);
    }
    QSettings store;
    store.beginGroup(key);
    const bool restoring = restoreView && store.contains("expanded");
    auto file = restoring ? store.value("file").toString() : QString();
    if (!items.contains(file) || inventory.entries.value(file).type == Entry::Directory) {
        file = book.firstScene;
        if (!book.errors.isEmpty() && items.contains(book.errors.firstKey()))
            file = book.errors.firstKey();
        if (!items.contains(file))
            file = "structure.toml";
    }
    auto index = [this](const QString &path) {
        auto item = items.value(path);
        return item ? item->index() : QModelIndex();
    };
    if (restoring) {
        for (auto path : store.value("expanded").toStringList())
            tree->setExpanded(index(path), true);
        auto selection = tree->selectionModel();
        selection->setCurrentIndex(index(store.value("cursor").toString()),
                                   QItemSelectionModel::NoUpdate);
        for (auto path : store.value("selected").toStringList())
            selection->select(index(path), QItemSelectionModel::Select | QItemSelectionModel::Rows);
        tree->doItemsLayout();
        tree->verticalScrollBar()->setValue(store.value("scroll").toInt());
    } else {
        tree->expand(index("manuscript"));
        for (auto ancestor = index(file).parent(); ancestor.isValid(); ancestor = ancestor.parent())
            tree->expand(ancestor);
        tree->setCurrentIndex(index(file));
    }
    if (inventory.entries.value(file).type == Entry::Directory)
        file.clear();
    open(index(file));
}
QStringList Browser::watchPaths() const {
    QStringList paths{files.path()};
    if (!names.source.missing && names.source.error.isEmpty())
        paths << files.path() + "/" + TreeNames::path;
    for (auto i = inventory.entries.cbegin(); i != inventory.entries.cend(); ++i)
        if (i->type == Entry::File || i->type == Entry::Directory)
            paths << files.path() + "/" + i.key();
    return paths;
}
bool Browser::diskChanged() const {
    return files.scan().entries != inventory.entries ||
           files.read(TreeNames::path, 8388608) != names.source;
}
void Browser::updateSizes() {
    auto name = preview->source->filename();
    if (auto b = documents.find(name)) {
        preview->updateSize(b->bytes.size());
    }
}
} // namespace rustaaja

namespace rustaaja {
QStringList Browser::selection() const {
    QStringList paths;
    for (auto index : tree->selectionModel()->selectedRows())
        paths << index.data(Path).toString();
    return paths;
}
Mutation Browser::dropBetween(const QStringList &paths, const QModelIndex &target,
                              bool below) const {
    Mutation request(Action::Move, paths);
    auto parent = target.parent();
    int start = target.row() + int(below);
    // Qt can report the same gap against either of its adjacent rows. A file
    // belongs inside a chapter, never alongside the chapter in its part.
    if (target.data(Kind).toInt() == Entry::Directory &&
        inventory.entries.value(paths.value(0)).type == Entry::File) {
        auto path = target.data(Path).toString();
        if (!below) {
            auto previous = tree->indexAbove(target).data(Path).toString();
            if (lastRegistered.value(previous).scene) {
                request.parent = parentPath(previous);
                return request;
            }
        }
        if (lastRegistered.contains(path) && parentPath(path) != "manuscript" &&
            !lastRegistered.value(path).scene) {
            parent = target;
            start = 0;
        }
    }
    request.parent = parent.data(Path).toString();
    for (int i = start; i < model.rowCount(parent); ++i) {
        auto name = model.index(i, 0, parent).data(Path).toString();
        if (!paths.contains(name) && lastRegistered.contains(name)) {
            request.before = name;
            break;
        }
    }
    return request;
}
void Browser::refreshStructure(const MutationResult &result, bool created) {
    preview->source->remember();
    preview->source->bind(nullptr, {}, true);
    save();
    documents.remap(result);
    QSettings store;
    store.beginGroup(key);
    QStringList expanded;
    for (auto name : store.value("expanded").toStringList()) {
        auto dest = mapped(name, result.moved);
        if (!dest.isEmpty())
            expanded << dest;
    }
    auto first = result.selected.value(0);
    if (ProjectFiles::otherFile(first))
        expanded << ProjectFiles::otherRoot;
    for (auto parent = parentPath(first); !parent.isEmpty(); parent = parentPath(parent))
        expanded << parent;
    store.setValue("expanded", expanded);
    store.setValue("selected", result.selected);
    store.setValue("cursor", first);
    store.setValue("file", created ? first : mapped(current, result.moved));
    items.clear();
    reload();
    if (tree->currentIndex().isValid())
        tree->scrollTo(tree->currentIndex());
}
} // namespace rustaaja
namespace rustaaja {
void Browser::updateSelectionCount() {
    auto paths = selection();
    const bool showSelection = !paths.empty() && (paths.size() != 1 || paths.first() != current);
    selectedWords->setVisible(showSelection);
    if (!known || !documents.registry.error.isEmpty())
        selectedWords->setText("Active words unavailable");
    QSet<QString> selected(paths.begin(), paths.end());
    QStringList missing;
    struct Total {
        qint64 words = 0;
        bool pending = false, unknown = false;
        void add(int count) {
            if (count < 0)
                unknown = true;
            else
                words += count;
        }
        QString label() const { return pending ? " · counting…" : unknown ? " · incomplete" : ""; }
    } manuscript, active;
    auto count = [&](const QString &path, Total &total) {
        auto b = documents.find(path);
        auto entry = inventory.entries.value(path);
        if (b && (b->dirty() || b->saved.stamp == entry.stamp)) {
            total.add(b->manuscriptCount());
        } else if (entry.type != Entry::File) {
            total.unknown = true;
        } else if (auto i = cached.constFind(path); i != cached.cend() && i->first == entry) {
            total.add(i->second);
        } else {
            total.pending = true;
            if (missing.size() < 16 && !missing.contains(path))
                missing << path;
        }
    };
    if (showSelection && known && documents.registry.error.isEmpty()) {
        // Count each active leaf once, even if several ancestors were selected.
        for (auto i = lastRegistered.cbegin(); i != lastRegistered.cend(); ++i) {
            if (!i->active || !i->scene)
                continue;
            const auto &path = i.key();
            auto parent = parentPath(path);
            if (selected.contains(path) || selected.contains(parent) ||
                selected.contains(parentPath(parent)) || selected.contains(path.section('/', 0, 0)))
                count(path, active);
        }
        selectedWords->setText(QString("%1 active words").arg(formatWordCount(active.words)) +
                               active.label());
    }
    if (onManuscriptCount) {
        const auto &entries = inventory.entries;
        for (auto i = entries.lowerBound("manuscript/");
             i != entries.end() && i.key().startsWith("manuscript/"); ++i)
            if (i->type == Entry::File && i.key().endsWith(".txt"))
                count(i.key(), manuscript);
        onManuscriptCount(
            QString(manuscript.words == 1 ? "Manuscript · %1 word" : "Manuscript · %1 words")
                .arg(formatWordCount(manuscript.words)) +
            manuscript.label());
    }
    if (missing.empty() || counting)
        return;
    counting = true;
    auto task = new QFutureWatcher<QMap<QString, int>>(this);
    auto registry = documents.registry;
    auto entries = inventory.entries;
    connect(task, &QFutureWatcherBase::finished, this, [this, task, entries, registry] {
        counting = false;
        if (registry == documents.registry) {
            auto result = task->result();
            for (auto i = result.cbegin(); i != result.cend(); ++i)
                if (entries.value(i.key()) == inventory.entries.value(i.key()))
                    cached[i.key()] = {entries.value(i.key()), i.value()};
        }
        task->deleteLater();
        updateSelectionCount();
    });
    task->setFuture(
        QtConcurrent::run([root = files.path(), entries, registry, paths = missing] {
            ProjectFiles disk(root);
            QMap<QString, int> result;
            for (auto &path : paths) {
                auto src = disk.read(path, 8388608);
                result[path] =
                    src.error.isEmpty() && !src.missing && src.stamp == entries.value(path).stamp
                        ? proseWords(src.bytes, registry)
                        : -1;
            }
            return result;
        }));
}
} // namespace rustaaja

namespace rustaaja {
Search Browser::snapshot(Query query) {
    Search result;
    result.query = query;
    result.root = files.path();
    if (current == "markup.toml") {
        auto prior = documents.registry;
        documents.refreshRegistry();
        if (prior != documents.registry)
            cached.clear();
    }
    result.registry = documents.registry;
    result.inventory = inventory.entries;
    if (!query.project) {
        auto path = preview->source->filename();
        auto b = documents.find(path);
        if (!b || inside(path, "assets"))
            result.error = "Open an editable text document first.";
        else
            result.add(documents, path, b->manuscript, preview->source->isFormatted());
        return result;
    }
    if (!known) {
        result.error = "Repair structure.toml before searching the project.";
        return result;
    }
    // Traverse the browser's registered order, including disabled and missing
    // scene entries. Optional loose text is always treated literally.
    auto visit = [&](auto &self, const QString &path) -> void {
        if (lastRegistered.value(path).scene) {
            result.add(documents, path, true, true);
            return;
        }
        auto entry = inventory.entries.value(path);
        if (entry.type == Entry::File && !lastRegistered.contains(path)) {
            if (ProjectFiles::otherFile(path) || (query.extras && path.endsWith(".txt")))
                result.add(documents, path, false, false);
            return;
        }
        for (const auto &child : inventory.children.value(path))
            self(self, child);
    };
    if (inventory.entries.contains("dedication.txt"))
        result.add(documents, "dedication.txt", true, true);
    visit(visit, "manuscript");
    visit(visit, "backmatter");
    if (query.otherFiles)
        visit(visit, ProjectFiles::otherRoot);
    return result;
}
bool Browser::reveal(const QString &path) {
    auto item = items.value(path);
    if (!item)
        return false;
    auto index = item->index();
    for (auto p = index.parent(); p.isValid(); p = p.parent())
        tree->expand(p);
    // A programmatic jump selects one file even when Ctrl is held.
    tree->selectionModel()->setCurrentIndex(index, QItemSelectionModel::ClearAndSelect |
                                                       QItemSelectionModel::Rows);
    tree->scrollTo(index);
    open(index);
    return preview->source->filename() == path;
}
} // namespace rustaaja

namespace rustaaja {
void Browser::diagnostics(const QList<QJsonObject> &events, bool validated) {
    QMap<QString, State> states;
    QMap<QString, QStringList> messages;
    for (auto i = lastRegistered.cbegin(); i != lastRegistered.cend(); ++i)
        if (i->active && i->scene)
            states[i.key()] = validated ? Passed : Unknown;
    for (const auto &event : events) {
        if (event["event"] != "diagnostic")
            continue;
        auto path = event["file"].toString();
        if (!items.contains(path))
            continue;
        messages[path] << event["code"].toString() + " · " + event["message"].toString();
        if (!lastRegistered.value(path).active)
            continue;
        if (event["severity"] == "error")
            states[path] = Error;
        if (event["severity"] == "warning" && states.value(path) != Error)
            states[path] = Warning;
    }
    const auto direct = states;
    for (auto i = direct.cbegin(); i != direct.cend(); ++i)
        for (auto parent = parentPath(i.key()); !parent.isEmpty(); parent = parentPath(parent))
            states[parent] = qMax(states.value(parent), i.value());
    for (auto i = items.cbegin(); i != items.cend(); ++i) {
        auto row = i.value();
        auto state = states.value(i.key());
        row->setData(int(state), Diagnostic);
        colorRow(row);
        auto tip = row->data(OriginalTip).toString();
        if (state == Passed)
            tip += "\nValidated";
        if (messages.contains(i.key()))
            tip += "\n" + messages.value(i.key()).join("\n").toHtmlEscaped();
        row->setToolTip(tip);
    }
}
} // namespace rustaaja
