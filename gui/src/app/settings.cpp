#include "app/settings.h"
#include <QApplication>
#include <QDir>
#include <QFontDatabase>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLockFile>
#include <QPalette>
#include <QSaveFile>
#include <QSettings>

namespace rustaaja {
namespace {
QVariantMap values(const Settings &s) {
    return {{"cli", s.cli},
            {"family", s.family},
            {"size", s.size},
            {"gutter", s.gutter},
            {"autosave", s.autosave},
            {"undo", s.undo},
            {"budget", s.budget},
            {"justify", s.justify},
            {"wrap", s.wrap},
            {"scheme", int(s.scheme)},
            {"zoomSteps", s.zoomSteps}};
}
// A list update must see the latest disk contents inside the lock. Avoid
// QSettings' per-process cache and unrelated preference writes for this list.
QString recentPath() { return QSettings().fileName() + ".recent.json"; }
bool readRecent(QStringList &list) {
    QFile file(recentPath());
    if (!file.exists())
        return true;
    if (!file.open(QIODevice::ReadOnly) || file.size() > 1024 * 1024)
        return false;
    auto doc = QJsonDocument::fromJson(file.readAll());
    if (!doc.isArray())
        return false;
    for (auto entry : doc.array()) {
        auto path = entry.toString();
        if (!QDir::isAbsolutePath(path))
            return false;
        if (!list.contains(path))
            list.append(path);
        if (list.size() == 12)
            break;
    }
    return true;
}
bool updateRecent(const QString &root) {
    auto path = recentPath();
    if (!QDir().mkpath(QFileInfo(path).absolutePath()))
        return false;
    QLockFile lock(path + ".lock");
    if (!lock.tryLock(500))
        return false;
    QStringList list;
    if (!root.isEmpty()) {
        if (!readRecent(list))
            return false;
        list.removeAll(root);
        list.prepend(root);
    }
    auto data = QJsonDocument(QJsonArray::fromStringList(list.mid(0, 12))).toJson();
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return false;
    if (!file.setPermissions(QFile::ReadOwner | QFile::WriteOwner))
        return false;
    return file.write(data) == data.size() && file.commit();
}
} // namespace
QStringList Settings::recent() {
    QStringList list;
    if (!readRecent(list))
        qWarning("Invalid local recent projects list. Clear recent projects to reset it.");
    return list;
}
bool Settings::remember(const QString &root) { return !root.isEmpty() && updateRecent(root); }
bool Settings::clearRecent() { return updateRecent({}); }
Settings Settings::load(QString &warning) {
    QSettings store;
    store.beginGroup("preferences");
    Settings s;
    bool bad = false;
    auto number = [&](QString key, int &dest, int low, int high) {
        bool ok;
        int n = store.value(key, dest).toInt(&ok);
        if (ok && n >= low && n <= high)
            dest = n;
        else
            bad = true;
    };
    auto flag = [&](QString key, bool &dest) {
        auto v = store.value(key, dest).toString();
        if (v == "true" || v == "false")
            dest = v == "true";
        else
            bad = true;
    };
    number("size", s.size, 6, 72);
    number("zoomSteps", s.zoomSteps, 4 - s.size, 144 - s.size);
    number("gutter", s.gutter, 0, 200);
    number("autosave", s.autosave, 1, 86400);
    number("undo", s.undo, 1, 1000000);
    number("budget", s.budget, 1, 8192);
    flag("wrap", s.wrap);
    flag("justify", s.justify);
    if (store.contains("scheme")) {
        int scheme = int(s.scheme);
        number("scheme", scheme, int(Scheme::Green), int(Scheme::Dark));
        s.scheme = Scheme(scheme);
    } else {
        bool amber = false;
        flag("amber", amber);
        if (amber)
            s.scheme = Scheme::Amber;
    }
    auto family = store.value("family", s.family).toString();
    if (!family.trimmed().isEmpty())
        s.family = family;
    else
        bad = true;
    auto cli = store.value("cli").toString();
    if (cli.isEmpty() || QFileInfo(cli).isAbsolute())
        s.cli = cli;
    else
        bad = true;
    if (bad || store.status() != QSettings::NoError)
        warning = "Some local preferences were invalid. Using defaults for those settings.";
    return s;
}
bool Settings::saveChanges(const Settings &before) const {
    QSettings store;
    store.beginGroup("preferences");
    auto old = values(before), next = values(*this);
    for (auto i = next.cbegin(); i != next.cend(); ++i)
        if (old[i.key()] != i.value())
            store.setValue(i.key(), i.value());
    store.sync();
    return store.status() == QSettings::NoError;
}
QFont Settings::font() const {
    auto families = QFontDatabase::families();
    for (auto name : {family, QString("DejaVu Serif"), QString("Liberation Serif")})
        if (families.contains(name, Qt::CaseInsensitive))
            return QFont(name, size);
    auto fallback = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    fallback.setPointSize(size);
    return fallback;
}
Theme Settings::theme() const {
    Theme t;
    t.scheme = scheme;
    if (scheme == Scheme::Amber) {
        t.ink = QColor("#e6bc82");
        t.selected = QColor("#ffebcf");
        t.selection = QColor("#634723");
    } else if (scheme == Scheme::Light) {
        t.page = "#faf7ef";
        t.ink = "#292f31";
        t.selection = "#345f75";
        t.selected = "#f6f7fa";
        t.window = "#edeae2";
        t.text = "#252c30";
        t.base = "#f7f5ef";
        t.alternate = "#e5e3db";
        t.button = "#e4e3da";
        t.control = "#e3e3da";
        t.border = "#bbc6c5";
        t.hover = "#cedddd";
        t.muted = "#495658";
        t.primaryText = "#faf7ef";
        t.focus = "#246185";
        t.divider = "#c8cec9";
        t.part = "#8b4617";
        t.chapter = "#225b86";
        t.dim = t.stale = "#60686a";
        t.error = "#a12534";
        t.warning = "#805300";
        t.success = "#206839";
    } else if (scheme == Scheme::Dark) {
        t.ink = "#c4c9d2";
        t.selected = "#eef1fa";
        t.selection = "#36496c";
        t.window = "#08090b";
        t.text = "#c7cbd4";
        t.base = "#030405";
        t.alternate = "#111318";
        t.button = "#14171c";
        t.control = "#15181d";
        t.border = "#343942";
        t.hover = "#242934";
        t.muted = "#9ca4b0";
        t.primaryText = "#08090b";
        t.divider = "#20242a";
    }
    return t;
}
void Theme::apply() const {
    QPalette p;
    for (auto role :
         {QPalette::WindowText, QPalette::Text, QPalette::ButtonText, QPalette::ToolTipText})
        p.setColor(role, text);
    p.setColor(QPalette::Window, window);
    p.setColor(QPalette::Base, base);
    p.setColor(QPalette::AlternateBase, alternate);
    p.setColor(QPalette::Button, button);
    p.setColor(QPalette::ToolTipBase, button);
    p.setColor(QPalette::Highlight, selection);
    p.setColor(QPalette::HighlightedText, selected);
    p.setColor(QPalette::Link, ink);
    p.setColor(QPalette::PlaceholderText, stale);
    for (auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText})
        p.setColor(QPalette::Disabled, role, stale);
    qApp->setPalette(p);
    const auto preview =
        scheme == Scheme::Green || scheme == Scheme::Amber
            ? QStringLiteral(
                  "QTextEdit#printPreviewText { background:#242520; color:#e4ddc9; padding:24px; }")
            : QStringLiteral("QTextEdit#printPreviewText { background:palette(base); "
                             "color:palette(text); padding:24px; }");
    qApp->setStyleSheet(preview + QString(R"(
        QMainWindow, QDialog, QMenuBar, QStatusBar, #rail { background:palette(window); }
        QMenuBar::item { padding:5px 10px; }
        QMenuBar::item:selected, QMenu::item:selected { background:%4; }
        QSplitter::handle { background:%5; }
        QWidget#page { background:%1; }
        QLabel#heading, QLabel#mark { color:%2; }
        QLabel#muted, QStatusBar { color:%6; }
        QLabel#section { color:%2; font-weight:600; }
        QPushButton { background:%7; padding:8px 14px; border:1px solid %8; border-radius:5px; }
        QPushButton:hover { background:%8; }
        QPushButton#primary { background:%2; color:%9; font-weight:600; }
        QPushButton#primary:hover { background:%3; color:%9; }
        QPushButton:focus { border:1px solid %10; }
        QPushButton:pressed { padding-top:9px; padding-bottom:7px; }
        QListWidget#recent { background:transparent; border:none; }
        QListWidget#recent::item { padding:8px 2px; }
        QListWidget#recent::item:hover { background:%7; }
        QTreeView#projectTree::item:hover:!selected { background:%7; }
        QToolBar#formatBar QToolButton:hover { background:%4; }
        QToolBar#formatBar QToolButton:pressed { background:%8; }
        QLabel#warning { color:%11; }
        QLineEdit, QSpinBox, QComboBox { padding:4px; }
    )")
                                      .arg(page.name(), ink.name(),
                                           scheme == Scheme::Light ? focus.name() : selected.name(),
                                           hover.name(), divider.name(), muted.name(),
                                           control.name(), border.name(), primaryText.name())
                                      .arg(focus.name(), warning.name()));
}
} // namespace rustaaja
