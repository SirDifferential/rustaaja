#include "app/browser.h"
#include <QApplication>
#include <QCryptographicHash>
#include <QHeaderView>
#include <QLabel>
#include <QScrollBar>
#include <QSettings>
#include <QVBoxLayout>

namespace rustaaja {
namespace {
QString rootLabel(const QString &path) {
    static const QMap<QString, QString> names = {{"manuscript", "Manuscript"},
                                                 {"backmatter", "Back matter"},
                                                 {"assets", "Assets"},
                                                 {"notes", "Notes"},
                                                 {"export-profiles", "Export profiles"},
                                                 {"dedication.txt", "Dedication · dedication.txt"}};
    return names.value(path, path);
}
} // namespace
Browser::Browser(const QString &root, Preview *viewer)
    : files(root), preview(viewer), documents(files), clock(files) {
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
    warning->setStyleSheet("color:#e4c347;");
    warning->setMaximumHeight(warning->fontMetrics().height() * 4);
    layout->addWidget(warning);
    tree = new QTreeView;
    tree->setObjectName("projectTree");
    tree->setModel(&model);
    tree->setHeaderHidden(true);
    tree->header()->setSectionResizeMode(QHeaderView::Stretch);
    tree->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    tree->setSelectionMode(QAbstractItemView::ExtendedSelection);
    tree->setEditTriggers(QAbstractItemView::NoEditTriggers);
    tree->setIndentation(14);
    tree->setFrameShape(QFrame::NoFrame);
    tree->setStyleSheet("QTreeView {background:transparent;} QTreeView::item {padding:5px 2px;} "
                        "QTreeView::item:hover:!selected {background:#26362e;}");
    tree->setAccessibleName("Project files");
    layout->addWidget(tree, 1);
    connect(tree, &QTreeView::clicked, this, [this](const QModelIndex &index) {
        if (!(QApplication::keyboardModifiers() & (Qt::ControlModifier | Qt::ShiftModifier)))
            open(index);
    });
    connect(tree, &QTreeView::activated, this, [this](const QModelIndex &index) {
        if (tree->selectionModel()->selectedRows().size() == 1 &&
            !(QApplication::keyboardModifiers() & (Qt::ControlModifier | Qt::ShiftModifier)))
            open(index);
    });
    reload();
}
void Browser::populate(const Catalog &book, const QString &parent, QStandardItem *item) {
    for (const auto &path : book.disk.children.value(parent)) {
        auto entry = book.disk.entries.value(path);
        auto reg = book.registered.value(path);
        auto name = path.section('/', -1);
        QString label = parent.isEmpty() ? rootLabel(path) : name;
        QString status;
        const bool managed = path.startsWith("manuscript/") || path.startsWith("backmatter/");
        if (book.registered.contains(path)) {
            if (!reg.heading.isEmpty())
                label = reg.heading + "\n" + name;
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
        row->setEditable(false);
        row->setData(path, Path);
        row->setData(status, Status);
        row->setData(reg.heading, Heading);
        row->setData(int(entry.type), Kind);
        QString tip = path;
        if (!reg.heading.isEmpty())
            tip.prepend(reg.heading + "\n");
        if (!status.isEmpty())
            tip += "\n" + status;
        if (book.errors.contains(path))
            tip += "\n" + book.errors.value(path);
        row->setToolTip(tip.toHtmlEscaped());
        if (!status.isEmpty() && status != "Active") {
            const bool dim =
                status == "Disabled" || status == "Inherited disabled" || status == "Unregistered";
            row->setForeground(dim ? QColor("#95a099") : QColor("#e4c347"));
        }
        if (parent.isEmpty()) {
            auto font = tree->font();
            font.setBold(true);
            row->setFont(font);
        }
        item->appendRow(row);
        items.insert(path, row);
        populate(book, path, row);
    }
}
void Browser::open(const QModelIndex &index) {
    auto path = index.data(Path).toString();
    auto entry = inventory.entries.value(path);
    auto pending = documents.find(path);
    if (entry.type == Entry::Directory && !(pending && pending->dirty()))
        return;
    current = path;
    bool scene = (known && lastRegistered.value(path).scene) || path == "dedication.txt";
    bool allowed = path == "book.toml" || path == "structure.toml" || path == "markup.toml" ||
                   (path.startsWith("export-profiles/") && path.endsWith(".toml")) ||
                   path.startsWith("notes/") || scene ||
                   ((path.startsWith("manuscript/") || path.startsWith("backmatter/")) &&
                    path.endsWith(".txt"));
    preview->showFile(files, path, entry, &documents, scene, locked || !allowed);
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
void Browser::reload() {
    if (!items.isEmpty())
        save();
    Catalog book(files);
    known = book.hasStructure;
    locked = book.unsupported;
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
    for (auto i = book.errors.cbegin(); i != book.errors.cend(); ++i)
        issues << i.key() + " · " + i.value();
    warning->setVisible(!issues.isEmpty());
    warning->setText(issues.value(0));
    warning->setToolTip(issues.join("\n").toHtmlEscaped());
    items.clear();
    model.clear();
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
    const bool restoring = store.contains("expanded");
    auto file = store.value("file").toString();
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
    for (auto i = inventory.entries.cbegin(); i != inventory.entries.cend(); ++i)
        if (i->type == Entry::File || i->type == Entry::Directory)
            paths << files.path() + "/" + i.key();
    return paths;
}
bool Browser::diskChanged() const { return files.scan().entries != inventory.entries; }
void Browser::updateSizes() {
    auto name = preview->source->filename();
    if (auto b = documents.find(name)) {
        preview->updateSize(b->bytes.size());
    }
}
} // namespace rustaaja
