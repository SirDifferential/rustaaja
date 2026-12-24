#include "app/browser.h"
#include "app/window.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenuBar>
#include <QMessageBox>
#include <QPushButton>
#include <QScopedValueRollback>
#include <QUrl>
#include <algorithm>

namespace rustaaja {
namespace {
bool confirm(QWidget *owner, QString label, QString warning, QStringList paths) {
    QMessageBox box(QMessageBox::Warning, "Change project", {}, QMessageBox::Cancel, owner);
    box.setTextFormat(Qt::PlainText);
    paths.removeDuplicates();
    box.setText(warning + "\nThere is no structural undo.\n\n" + paths.mid(0, 5).join("\n"));
    if (paths.size() > 5) {
        box.setInformativeText(
            QString("%1 items in total. See details for the full list.").arg(paths.size()));
        box.setDetailedText(paths.join("\n"));
    }
    auto accept = box.addButton(label, QMessageBox::DestructiveRole);
    box.setDefaultButton(QMessageBox::Cancel);
    box.exec();
    return box.clickedButton() == accept;
}
bool form(QWidget *owner, Mutation &m, const Catalog &book, QString heading) {
    auto first = m.paths.value(0);
    auto reg = book.registered.value(first);
    bool edit = m.action == Action::Properties;
    bool registration = m.action == Action::Move;
    bool scene = m.action == Action::Scene;
    bool generic =
        m.action == Action::Text || m.action == Action::Folder || m.action == Action::Rename;
    QDialog dialog(owner);
    dialog.setWindowTitle(heading);
    QFormLayout layout(&dialog);
    auto path = new QLabel(edit || registration || m.action == Action::Rename ? first : m.parent);
    path->setTextFormat(Qt::PlainText);
    path->setWordWrap(true);
    layout.addRow(edit || registration || m.action == Action::Rename ? "Item" : "Folder", path);
    QLineEdit *name = nullptr, *title = nullptr, *visual = nullptr;
    QCheckBox *number = nullptr;
    QComboBox *separator = nullptr;
    if (!edit && !registration) {
        name = new QLineEdit;
        name->setObjectName("diskName");
        if (m.action == Action::Rename)
            name->setText(first.section('/', -1));
        else if (scene || m.action == Action::Text)
            name->setText(".txt");
        name->setSelection(0, name->text().size() - (name->text().endsWith(".txt") ? 4 : 0));
        layout.addRow("Name on disk", name);
        if (m.action == Action::Rename || scene || m.action == Action::Chapter ||
            m.action == Action::Part) {
            visual = new QLineEdit(m.visualName.value_or(QString()));
            visual->setObjectName("visualName");
            visual->setPlaceholderText(name->text());
            QObject::connect(name, &QLineEdit::textChanged, visual, &QLineEdit::setPlaceholderText);
            layout.addRow("Visual name", visual);
        }
    }
    if (edit && reg.scene) {
        separator = new QComboBox;
        separator->addItems({"default", "none", "rule", "space", "image"});
        separator->setCurrentText(reg.separator);
        layout.addRow("Separator after", separator);
    } else if (!scene && !generic) {
        title = new QLineEdit(edit ? reg.title : QString());
        title->setObjectName("publishedTitle");
        layout.addRow("Published title", title);
        if (parentPath(m.parent) == "manuscript") {
            number = new QCheckBox("Numbered chapter");
            number->setChecked(!edit || reg.numbered);
            layout.addRow(number);
        }
    }
    auto buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    layout.addRow(buttons);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    dialog.setMinimumWidth(380);
    if (!dialog.exec())
        return false;
    if (separator) {
        m.separator = separator->currentText();
        return m.separator != reg.separator;
    }
    if (name)
        m.name = name->text();
    if (visual)
        m.visualName = visual->text();
    if (title)
        m.title = title->text();
    if (number)
        m.numbered = number->isChecked();
    return true;
}
bool prepareMove(QWidget *owner, Mutation &m, const Structure &snapshot) {
    const auto &book = snapshot.book;
    auto path = m.paths.first();
    if (m.parent.isEmpty())
        return false;
    if (ProjectFiles::otherDestination(m.parent))
        return true;
    auto registered = book.registered.contains(path);
    if (!registered && !inside(m.parent, "assets"))
        m.confirmed = true;
    const bool chapterTarget =
        parentPath(m.parent) == "manuscript" && book.registered.contains(m.parent);
    if (m.parent == "manuscript" || m.parent == "backmatter" || chapterTarget) {
        for (const auto &item : m.paths) {
            if (book.disk.entries.value(item).type != Entry::Directory)
                continue;
            const auto saved = snapshot.names.saved.value(item);
            const auto current = book.registered.constFind(item);
            if (current != book.registered.cend()) {
                // Only an untitled chapter promoted to a part needs a new title.
                if (m.parent != "manuscript" || parentPath(parentPath(item)) != "manuscript" ||
                    !current->title.isEmpty() || saved.partTitle)
                    continue;
                const auto children = book.disk.children.value(item);
                if (std::any_of(children.cbegin(), children.cend(), [&](const QString &child) {
                        return book.registered.contains(child);
                    }))
                    continue;
            } else if (chapterTarget ? (saved.chapterTitle || saved.partTitle)
                                     : (!saved.chapterTitle.value_or(QString()).isEmpty() ||
                                        (m.parent == "manuscript" && saved.partTitle))) {
                continue;
            }
            Mutation entry(Action::Move, {item});
            entry.parent = m.parent;
            if (!form(owner, entry, book, "Register in manuscript"))
                return false;
            m.folders.insert(item, {entry.title, entry.numbered});
        }
    }
    if (registered && (inside(path, "backmatter") != inside(m.parent, "backmatter")))
        return m.confirmed = confirm(
                   owner, "Move", "Move between manuscript and back matter into " + m.parent + "?",
                   m.paths);
    return true;
}
} // namespace
void Window::attachStructure() {
    auto tree = browser->view();
    auto menu = new QMenu(tree);
    menu->setObjectName("treeMenu");
    auto add = [this, menu](QString label, Action action, QString parent = {}) {
        auto item = menu->addAction(label);
        connect(item, &QAction::triggered, this, [this, action, parent] {
            Mutation m(action, browser->selection());
            m.parent = parent;
            mutate(m);
        });
        return item;
    };
    add("New scene…", Action::Scene);
    add("New chapter…", Action::Chapter);
    add("New part…", Action::Part, "manuscript");
    add("New back matter chapter…", Action::Chapter, "backmatter");
    menu->addSeparator();
    auto rename = add("Rename…", Action::Rename);
    auto remove = add("Delete…", Action::Remove);
    auto properties = add("Properties…", Action::Properties);
    menu->addSeparator();
    add("Open in file browser", Action::Reveal);

    rename->setShortcut(Qt::Key_F2);
    remove->setShortcut(QKeySequence::Delete);
    for (auto action : {rename, remove}) {
        action->setShortcutContext(Qt::WidgetShortcut);
        tree->addAction(action);
    }
    tree->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(tree, &QWidget::customContextMenuRequested, this, [tree, menu, properties](QPoint p) {
        auto index = tree->indexAt(p);
        if (!index.isValid())
            return;
        if (!tree->selectionModel()->isSelected(index))
            tree->setCurrentIndex(index);
        properties->setEnabled(tree->selectionModel()->selectedRows().size() == 1 &&
                               index.data(Browser::HasProperties).toBool());
        menu->popup(tree->viewport()->mapToGlobal(p));
    });
    browser->onMutation = [this](Mutation m) { mutate(m); };
}
void Window::mutate(Mutation m) {
    if (!browser || syncing || compiling)
        return;
    auto first = m.paths.value(0);
    auto op = m.action;
    if (op == Action::Reveal) {
        auto dir = browser->projectFiles().scan().entries.value(first).type == Entry::Directory
                       ? first
                       : parentPath(first);
        if (!QDesktopServices::openUrl(QUrl::fromLocalFile(root + "/" + dir)))
            notice("Could not open the file manager.");
        return;
    }
    if (unsafeStructure || browser->locked) {
        notice("Structural changes are locked. Check the project and reopen it.");
        return;
    }
    bool stale = browser->diskChanged();
    if (!sync(true))
        return;
    if (stale || browser->diskChanged()) {
        notice("The project changed. Review the refreshed tree and retry.");
        return;
    }
    QScopedValueRollback guard(syncing, true);
    Structure snapshot(browser->projectFiles());
    const auto &book = snapshot.book;
    if (!book.hasStructure || book.unsupported || !book.errors.empty()) {
        notice("Repair the project configuration before changing the structure.");
        return;
    }
    bool file = book.disk.entries.value(first).type == Entry::File;
    QString folder = file ? parentPath(first) : first;
    if ((op == Action::Remove || op == Action::Move || op == Action::Rename) &&
        std::any_of(m.paths.cbegin(), m.paths.cend(), [](const QString &p) {
            return !(p.startsWith("manuscript/") || p.startsWith("backmatter/") ||
                     ProjectFiles::otherFile(p) || p.startsWith("assets/"));
        })) {
        notice("Project roots and configuration files are protected.");
        return;
    }
    QString title;
    switch (op) {
    case Action::Part:
        title = "New part";
        break;
    case Action::Chapter:
        if (m.parent.isEmpty())
            m.parent = inside(folder, "backmatter") ? "backmatter" : folder.section('/', 0, 1);
        if (m.parent != "backmatter" &&
            (!book.registered.contains(m.parent) || parentPath(m.parent) != "manuscript")) {
            notice("Select a part for the chapter.");
            return;
        }
        title = "New chapter";
        break;
    case Action::Scene:
        m.parent = folder;
        if (!book.registered.contains(folder) || parentPath(folder) == "manuscript") {
            notice("Select a chapter for the scene.");
            return;
        }
        title = "New scene";
        break;
    case Action::Text:
    case Action::Folder:
        m.parent = ProjectFiles::otherFile(folder) ? folder : ProjectFiles::otherRoot;
        title = op == Action::Text ? "New text file" : "New folder";
        break;
    case Action::Properties:
    case Action::Rename:
        if (m.paths.size() != 1 || (op == Action::Properties && !book.registered.contains(first))) {
            notice("Select one eligible item.");
            return;
        }
        m.parent = parentPath(first);
        if (op == Action::Properties)
            title = "Properties";
        else if (m.name.isEmpty()) {
            title = "Rename";
            m.visualName = snapshot.names.label(first);
        }
        break;
    case Action::Move:
        if (first.isEmpty() || !prepareMove(this, m, snapshot))
            return;
        break;
    case Action::Remove: {
        QStringList all;
        for (auto &path : m.paths)
            all << snapshot.contents(path);
        if (all.isEmpty() || !confirm(this, "Delete permanently",
                                      "Permanently delete these local files and folders from disk, "
                                      "including all listed descendants?",
                                      all))
            return;
        m.confirmed = true;
        break;
    }
    default:
        break;
    }
    if (!title.isEmpty() && !form(this, m, book, title))
        return;
    if (!browser->documents.dirty().empty()) {
        notice("Save changes and retry.");
        return;
    }
    auto result = snapshot.apply(m);
    unsafeStructure = result.unsafe;
    if (result.committed)
        browser->refreshStructure(result, op == Action::Text || op == Action::Scene);
    else
        browser->reload();
    watch();
    updateCounts();
    if (client && client->busy()) {
        recheck = true;
        client->invalidate();
    } else
        run(false);
    if (!result.error.isEmpty()) {
        QMessageBox error(QMessageBox::Warning, "Project change", {}, QMessageBox::Ok, this);
        error.setTextFormat(Qt::PlainText);
        error.setText(
            result.error +
            (result.unsafe ? "\nChanges locked. Inspect the project before reopening." : ""));
        error.exec();
    }
}
} // namespace rustaaja
