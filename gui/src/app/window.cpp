#include "app/window.h"
#include "app/browser.h"
#include "app/build.h"
#include "version.h"
#include <QApplication>
#include <QCloseEvent>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenuBar>
#include <QMessageBox>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QSettings>
#include <QSplitter>
#include <QStatusBar>
#include <QVBoxLayout>
#include <QWindow>
#include <utility>

namespace rustaaja {
namespace {
QIcon bookIcon(QColor color) {
    QIcon icon;
    for (int size : {16, 32, 48, 64, 96, 128, 256}) {
        QPixmap pixmap(size, size);
        pixmap.fill(Qt::transparent);
        QPainter painter(&pixmap);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.scale(size / 48.0, size / 48.0);
        painter.setPen(QPen(color, 2.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        QPainterPath leaf;
        leaf.moveTo(24, 16);
        leaf.quadTo(18, 10, 7, 10);
        leaf.lineTo(7, 33);
        leaf.quadTo(18, 33, 24, 39);
        leaf.closeSubpath();
        leaf.moveTo(3, 15);
        leaf.lineTo(3, 37);
        leaf.quadTo(11, 37, 17, 40);
        painter.drawPath(leaf);
        painter.translate(48, 0);
        painter.scale(-1, 1);
        painter.drawPath(leaf);
        painter.end();
        icon.addPixmap(pixmap);
    }
    return icon;
}
QLabel *label(QString text, QString name = {}) {
    auto l = new QLabel(text);
    l->setObjectName(name);
    l->setTextFormat(Qt::PlainText);
    l->setWordWrap(true);
    return l;
}
QString newProjectFolder(QWidget *parent) {
    QDialog dialog(parent);
    dialog.setWindowTitle("New project");
    auto layout = new QVBoxLayout(&dialog);
    auto prompt = new QLabel("&Project folder", &dialog);
    layout->addWidget(prompt);
    auto row = new QHBoxLayout;
    layout->addLayout(row);
    auto path = new QLineEdit(&dialog);
    prompt->setBuddy(path);
    path->setPlaceholderText(QDir::current().filePath("My book"));
    path->setMinimumWidth(path->fontMetrics().averageCharWidth() * 45);
    row->addWidget(path);
    auto browse = new QPushButton("&Browse…", &dialog);
    browse->setAutoDefault(false);
    row->addWidget(browse);
    QObject::connect(browse, &QPushButton::clicked, &dialog, [&] {
        auto folder = QFileDialog::getExistingDirectory(&dialog, "Choose a folder", path->text());
        if (!folder.isEmpty()) {
            path->setText(folder.endsWith('/') ? folder : folder + '/');
            path->setFocus();
        }
    });
    layout->addWidget(
        label("Enter a new folder name inside an existing folder, or choose an empty folder."));
    auto buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    auto create = buttons->button(QDialogButtonBox::Ok);
    create->setText("Create");
    create->setDefault(true);
    create->setEnabled(false);
    QObject::connect(path, &QLineEdit::textChanged, create, [create](const QString &text) {
        create->setEnabled(!text.trimmed().isEmpty());
    });
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttons);
    return dialog.exec() == QDialog::Accepted ? QDir(path->text()).path() : QString();
}
QString about() {
    return QString("rustaaja %1\nBuild %2\n%3 · %4\n\nSoftware license unspecified.\n\nQt %5 · The "
                   "Qt Company and contributors\nLGPL v3, GPL or commercial terms.\n\ntoml++ · "
                   "Mark Gillard and contributors\nMIT license.")
        .arg(version, revision, QSysInfo::prettyProductName(), QSysInfo::currentCpuArchitecture(),
             qVersion());
}
} // namespace
Window::Window(QString cli) : overrideCli(cli) {
    QString warning;
    settings = Settings::load(warning);
    setWindowTitle("rustaaja");
    auto file = menuBar()->addMenu("&File");
    createAction = file->addAction("&New project…", QKeySequence::New, this, [this] {
        auto dir = newProjectFolder(this);
        if (!dir.isEmpty())
            openProject(dir, true);
    });
    openAction = file->addAction("&Open project…", QKeySequence::Open, this, [this] {
        auto dir = QFileDialog::getExistingDirectory(this, "Open a project folder");
        if (!dir.isEmpty())
            openProject(dir);
    });
    history = file->addMenu("&Recent projects");
    file->addSeparator();
    setupEditor(file);
    buildAction = file->addAction("&Build…", this, [this] {
        if (!browser)
            return;
        if (!buildDialog)
            buildDialog = new BuildDialog(*this);
        buildDialog->present();
    });
    buildAction->setEnabled(false);
    projectMenu = menuBar()->addMenu("&Project");
    projectMenu->setEnabled(false);
    preferences = file->addAction("O&ptions…", QKeySequence("Ctrl+,"), this, [this] {
        if (options(this, settings))
            apply();
    });
    file->addSeparator();
    file->addAction("&Quit", QKeySequence::Quit, this, &QWidget::close);
    menuBar()->addMenu("&Help")->addAction(
        "&About rustaaja", this, [this] { QMessageBox::about(this, "About rustaaja", about()); });
    split = new QSplitter;
    split->setChildrenCollapsible(false);
    split->setHandleWidth(3);
    setCentralWidget(split);
    auto rail = new QWidget;
    rail->setObjectName("rail");
    rail->setMinimumWidth(178);
    auto left = new QVBoxLayout(rail);
    left->setContentsMargins(18, 24, 18, 18);
    left->setSpacing(12);
    auto brand = label("rustaaja", "mark");
    auto font = brand->font();
    font.setBold(true);
    font.setPointSize(17);
    brand->setFont(font);
    left->addWidget(brand);
    auto button = [&](QAction *action, QString text) {
        auto b = new QPushButton(text);
        connect(b, &QPushButton::clicked, action, &QAction::trigger);
        connect(action, &QAction::changed, b, [=] { b->setEnabled(action->isEnabled()); });
        left->addWidget(b);
        return b;
    };
    button(openAction, "Open project…")->setObjectName("primary");
    button(createAction, "New project…");
    left->addSpacing(14);
    left->addWidget(label("Recent projects", "section"));
    empty = label("No recent projects", "muted");
    left->addWidget(empty);
    recent = new QListWidget;
    recent->setObjectName("recent");
    recent->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    recent->setTextElideMode(Qt::ElideMiddle);
    left->addWidget(recent, 1);
    connect(recent, &QListWidget::itemActivated, this,
            [this](QListWidgetItem *item) { openProject(item->data(Qt::UserRole).toString()); });
    button(preferences, "Options…");
    split->addWidget(rail);
    auto page = new QWidget;
    page->setObjectName("page");
    page->setAttribute(Qt::WA_StyledBackground);
    auto right = new QVBoxLayout(page);
    right->setContentsMargins(28, 30, 28, 30);
    right->setSpacing(15);
    right->addStretch();
    emblem = label("");
    emblem->setAlignment(Qt::AlignCenter);
    right->addWidget(emblem);
    caption = label("WELCOME", "muted");
    heading = label("Open a book", "heading");
    detail = label("Choose a project folder or start a new book in a new or empty folder.");
    folder = label("", "muted");
    folder->setTextInteractionFlags(Qt::TextSelectableByMouse);
    for (auto line : {caption, heading, detail, folder}) {
        line->setAlignment(Qt::AlignCenter);
        line->setMinimumWidth(1);
        line->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        right->addWidget(line);
    }
    check = new QPushButton("Check again");
    check->setVisible(false);
    connect(check, &QPushButton::clicked, this, [this] {
        if (client && client->busy())
            client->cancel();
        else {
            if (browser)
                sync(false);
            if (!client || !client->busy())
                run(false);
        }
    });
    right->addWidget(check, 0, Qt::AlignHCenter);
    right->addStretch();
    split->addWidget(page);
    split->setStretchFactor(1, 1);
    split->setSizes({268, 652});
    resize(920, 580);
    QSettings store;
    if (store.contains("window/geometry") &&
        !restoreGeometry(store.value("window/geometry").toByteArray()))
        warning = "Invalid window geometry. Using the default size.";
    if (store.contains("window/split") &&
        !split->restoreState(store.value("window/split").toByteArray()))
        warning = "Invalid splitter position. Using default widths.";
    statusBar()->setSizeGripEnabled(false);
    connect(history, &QMenu::aboutToShow, this, &Window::refresh);
    connect(&session, &Session::activationRequested, this, [this] {
        if (isMinimized())
            showNormal();
        if (windowHandle())
            windowHandle()->requestActivate();
        QApplication::alert(this);
        notice("This project is already open here.");
    });
    refresh();
    apply();
    if (!warning.isEmpty())
        notice(warning);
}
Window::~Window() { delete client; }
void Window::notice(QString text) {
    statusBar()->showMessage(text, 15000);
    qInfo().noquote() << text;
}
void Window::apply() {
    settings.theme().apply();
    if (browser) {
        browser->preview->apply(settings);
        configureEditor();
    }
    setWindowIcon(bookIcon(settings.theme().ink));
    emblem->setPixmap(windowIcon().pixmap(QSize(56, 56), devicePixelRatioF()));
    auto font = settings.font();
    font.setPointSize(qBound(20, settings.size + 12, 40));
    heading->setFont(font);
    QSettings store;
    if (font.family() != settings.family &&
        store.value("fontNotice").toString() != settings.family) {
        notice(QString("%1 is unavailable. Using %2. Change the typeface in Options.")
                   .arg(settings.family, font.family()));
        store.setValue("fontNotice", settings.family);
    }
}
void Window::refresh() {
    recent->clear();
    history->clear();
    auto list = Settings::recent();
    for (auto path : list) {
        auto action = history->addAction(QString(path).replace("&", "&&"));
        connect(action, &QAction::triggered, this, [this, path] { openProject(path); });
        auto item = new QListWidgetItem(QFileInfo(path).fileName(), recent);
        item->setData(Qt::UserRole, path);
        item->setToolTip(path.toHtmlEscaped());
    }
    empty->setVisible(list.isEmpty());
    history->addSeparator();
    history->addAction("&Clear recent projects", this, [this] {
        if (!Settings::clearRecent())
            notice("Could not clear recent projects.");
        refresh();
    });
}
void Window::changeEvent(QEvent *event) {
    QMainWindow::changeEvent(event);
    if (event->type() == QEvent::ActivationChange && isActiveWindow() && !history->isVisible())
        refresh();
}
void Window::setDirty(bool dirty) {
    setWindowTitle(root.isEmpty() ? "rustaaja" : root + " — rustaaja" + (dirty ? "*" : ""));
}
bool Window::openProject(QString path, bool create) {
    if (!pending.isEmpty())
        return false;
    QString error;
    path = Session::resolve(path, create, error);
    if (path.isEmpty()) {
        notice(error);
        return false;
    }
    if (!root.isEmpty()) {
        if (Session::activate(path)) {
            notice("Project already open. Switch to its window if it did not come forward.");
            return false;
        }
        QStringList args;
        if (!overrideCli.isEmpty())
            args << "--cli" << overrideCli;
        if (create)
            args << "--new";
        args << path;
        if (!Session::spawn(args)) {
            notice("Could not start another rustaaja window.");
            return false;
        }
        return true;
    }
    auto claim = session.claim(path);
    if (claim != Session::Owned) {
        notice(claim == Session::Duplicate ? "Project already open. Switch to its existing window."
                                           : "Cannot secure exclusive access to this project.");
        return false;
    }
    if (create) {
        pending = path;
        run(true);
    } else
        enter(path);
    return true;
}
void Window::enter(QString path, bool created) {
    root = path;
    setDirty(false);
    auto preview = new Preview;
    preview->apply(settings);
    browser = new Browser(root, preview, created);
    for (auto old : {split->replaceWidget(0, browser), split->replaceWidget(1, preview)}) {
        old->hide();
        old->setParent(this);
    }
    detail->setAlignment(Qt::AlignLeft);
    detail->setMaximumHeight(detail->fontMetrics().height() * 4);
    browser->layout()->addWidget(detail);
    browser->layout()->addWidget(check);
    startEditor();
    buildAction->setEnabled(true);
    attachStructure();
    authorTools();
    browser->show();
    preview->show();
    if (created)
        preview->source->setFocus();
    if (!Settings::remember(root))
        notice(
            "Could not update recent projects. Check permissions or clear the list to reset it.");
    refresh();
    run(false);
}
void Window::run(bool create) {
    if (client)
        client->deleteLater();
    client = new CliClient(overrideCli.isEmpty() ? settings.cli : overrideCli, this);
    connect(client, &CliClient::finished, this, &Window::finished);
    createAction->setEnabled(!create);
    openAction->setEnabled(!create);
    recent->setEnabled(!create);
    history->setEnabled(!create);
    preferences->setEnabled(false);
    caption->setText(create ? "NEW PROJECT" : "PROJECT");
    detail->setText(create ? "Creating project…" : "Reading project structure…");
    check->show();
    check->setText("Cancel");
    client->start({create ? pending : root, {create ? "init" : "tree"}});
}
void Window::finished(const Result &result) {
    if (recheck) {
        recheck = false;
        run(false);
        return;
    }
    createAction->setEnabled(true);
    openAction->setEnabled(true);
    recent->setEnabled(true);
    history->setEnabled(true);
    preferences->setEnabled(true);
    check->setText("Check again");
    QString message = result.message;
    int enabled = 0, count = 0;
    for (const auto &event : result.events) {
        if (event["event"] == "tree_node" && event["kind"] == "scene") {
            ++count;
            if (event["effective_enabled"].toBool())
                ++enabled;
        }
        if (event["event"] == "diagnostic" && event["severity"] == "error") {
            message = event["code"].toString() + " · " + event["message"].toString();
            break;
        }
    }
    if (!pending.isEmpty()) {
        auto path = std::exchange(pending, {});
        if (result.outcome == Outcome::Success) {
            enter(path, true);
            return;
        }
        session.release();
        check->hide();
        if (result.outcome == Outcome::Cancelled) {
            caption->setText("CREATION CANCELLED");
            message =
                "Check the destination before retrying. Any files already created are still there.";
        } else
            caption->setText("CREATION FAILED");
    }
    if (result.outcome == Outcome::Success) {
        detail->setText(QString("%1 of %2 registered scenes enabled").arg(enabled).arg(count));
    } else
        detail->setText(message);
    detail->setToolTip(detail->text().toHtmlEscaped());
}
void Window::closeEvent(QCloseEvent *event) {
    if (compiling) {
        event->ignore();
        return;
    }
    if (!pending.isEmpty()) {
        notice("Wait for project creation to finish or cancel it before closing.");
        event->ignore();
        return;
    }
    if (browser) {
        if (!sync(true, true)) {
            event->ignore();
            return;
        }
        saveTime();
        browser->save();
    }
    QSettings store;
    store.setValue("window/geometry", saveGeometry());
    store.setValue("window/split", split->saveState());
    store.sync();
    QMainWindow::closeEvent(event);
}
} // namespace rustaaja
