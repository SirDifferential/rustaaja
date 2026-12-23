#include "app/browser.h"
#include "app/window.h"
#include <QCheckBox>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMenuBar>
#include <QMessageBox>
#include <QPushButton>
#include <QScopedValueRollback>
#include <QShortcut>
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
    auto path = new QLabel(edit || m.action == Action::Rename ? first : m.parent);
    path->setTextFormat(Qt::PlainText);
    path->setWordWrap(true);
    layout.addRow(edit || m.action == Action::Rename ? "Item" : "Folder", path);
    QLineEdit *name = nullptr, *title = nullptr, *visual = nullptr;
    QCheckBox *number = nullptr;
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
    if (!scene && !generic) {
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
bool prepareMove(QWidget *owner, Mutation &m, const Catalog &book) {
    auto path = m.paths.first();
    if (m.parent.isEmpty()) {
        QStringList folders;
        if (!inside(path, "assets"))
            folders = {"notes", "manuscript", "backmatter"};
        for (auto i = book.disk.entries.cbegin(); i != book.disk.entries.cend(); ++i) {
            if (i->type != Entry::Directory || inside(i.key(), path))
                continue;
            if (inside(path, "assets")
                    ? inside(i.key(), "assets")
                    : book.registered.contains(i.key()) || i.key().startsWith("notes/"))
                folders << i.key();
        }
        m.parent = QInputDialog::getItem(owner, "Move or register", "Destination folder", folders,
                                         0, false);
        if (m.parent.isEmpty())
            return false;
    }
    if (inside(m.parent, "notes"))
        return true;
    auto registered = book.registered.contains(path);
    if (!registered && !inside(m.parent, "assets")) {
        m.confirmed = book.disk.entries.value(path).type == Entry::File ||
                      form(owner, m, book, "Register in manuscript");
        return m.confirmed;
    }
    if (registered && (inside(path, "backmatter") != inside(m.parent, "backmatter")))
        return m.confirmed = confirm(
                   owner, "Move", "Move between manuscript and back matter into " + m.parent + "?",
                   m.paths);
    return true;
}
} // namespace
void Window::setupStructure() {
    projectMenu = menuBar()->addMenu("&Project");
    projectMenu->setEnabled(false);
    auto add = [this](QString label, Action action, QString parent = {}) {
        auto item = projectMenu->addAction(label);
        connect(item, &QAction::triggered, this, [this, action, parent] {
            Mutation m(action, browser->selection());
            m.parent = parent;
            mutate(m);
        });
        return item;
    };
    add("New part…", Action::Part, "manuscript");
    add("New chapter…", Action::Chapter);
    add("New back matter chapter…", Action::Chapter, "backmatter");
    add("New scene…", Action::Scene);
    add("New note…", Action::Text);
    add("New notes folder…", Action::Folder);
    projectMenu->addSeparator();
    add("Rename…", Action::Rename)->setShortcut(Qt::Key_F2);
    auto properties = add("Properties…", Action::Properties);
    connect(projectMenu, &QMenu::aboutToShow, this, [this, properties] {
        if (!browser)
            return;
        auto paths = browser->selection();
        properties->setEnabled(paths.size() == 1 &&
                               browser->view()->currentIndex().data(Browser::Kind).toInt() ==
                                   Entry::Directory);
    });
    add("Remove from build", Action::Disable);
    add("Restore to build", Action::Enable);
    add("Move or register…", Action::Move);
    add("Move to notes", Action::Move, "notes");
    projectMenu->addSeparator();
    add("Reveal in file manager", Action::Reveal);
    add("Delete from disk…", Action::Remove);
}
void Window::attachStructure() {
    projectMenu->setEnabled(true);
    auto tree = browser->view();
    tree->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(tree, &QWidget::customContextMenuRequested, this,
            [this, tree](QPoint p) { projectMenu->popup(tree->viewport()->mapToGlobal(p)); });
    new QShortcut(
        QKeySequence::Delete, tree,
        [this] { mutate(Mutation(Action::Remove, browser->selection())); }, Qt::WidgetShortcut);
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
                     p.startsWith("notes/") || p.startsWith("assets/"));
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
        m.parent = inside(folder, "notes") ? folder : "notes";
        title = op == Action::Text ? "New note" : "New notes folder";
        break;
    case Action::Properties:
    case Action::Rename:
        if (m.paths.size() != 1 ||
            (op == Action::Properties && (file || !book.registered.contains(first)))) {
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
        if (first.isEmpty() || !prepareMove(this, m, book))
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
