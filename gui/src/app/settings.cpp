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
    return {{"cli", s.cli},       {"family", s.family},     {"size", s.size},
            {"gutter", s.gutter}, {"autosave", s.autosave}, {"undo", s.undo},
            {"budget", s.budget}, {"justify", s.justify},   {"wrap", s.wrap},
            {"amber", s.amber}};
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
    number("gutter", s.gutter, 0, 200);
    number("autosave", s.autosave, 1, 86400);
    number("undo", s.undo, 1, 1000000);
    number("budget", s.budget, 1, 8192);
    flag("wrap", s.wrap);
    flag("justify", s.justify);
    flag("amber", s.amber);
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
    if (amber) {
        t.ink = QColor("#e6bc82");
        t.selected = QColor("#ffebcf");
        t.selection = QColor("#634723");
    }
    return t;
}
void Theme::apply() const {
    QPalette p;
    for (auto role :
         {QPalette::WindowText, QPalette::Text, QPalette::ButtonText, QPalette::ToolTipText})
        p.setColor(role, QColor("#d4dfd8"));
    p.setColor(QPalette::Window, QColor("#151b19"));
    p.setColor(QPalette::Base, QColor("#0d1210"));
    p.setColor(QPalette::AlternateBase, QColor("#1a231e"));
    p.setColor(QPalette::Button, QColor("#23302b"));
    p.setColor(QPalette::ToolTipBase, QColor("#23302b"));
    p.setColor(QPalette::Highlight, selection);
    p.setColor(QPalette::HighlightedText, selected);
    p.setColor(QPalette::Link, ink);
    p.setColor(QPalette::PlaceholderText, stale);
    for (auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText})
        p.setColor(QPalette::Disabled, role, stale);
    qApp->setPalette(p);
    qApp->setStyleSheet(QString(R"(
        QMainWindow, QDialog, QMenuBar, QStatusBar, #rail { background:#151b19; }
        QMenuBar::item { padding:5px 10px; }
        QMenuBar::item:selected, QMenu::item:selected { background:#304039; }
        QSplitter::handle { background:#29372f; }
        QWidget#page { background:%1; }
        QLabel#heading, QLabel#mark { color:%2; }
        QLabel#muted, QStatusBar { color:#a0b1a6; }
        QLabel#section { color:%2; font-weight:600; }
        QPushButton { background:#26362e; padding:8px 14px; border:1px solid #354c3e; border-radius:5px; }
        QPushButton:hover { background:#354c3e; }
        QPushButton#primary { background:%2; color:#0a1a0e; font-weight:600; }
        QPushButton#primary:hover { background:%3; }
        QPushButton:focus { border:1px solid #93b7de; }
        QPushButton:pressed { padding-top:9px; padding-bottom:7px; }
        QListWidget#recent { background:transparent; border:none; }
        QListWidget#recent::item { padding:8px 2px; }
        QListWidget#recent::item:hover { background:#26362e; }
        QLineEdit, QSpinBox, QComboBox { padding:4px; }
    )")
                            .arg(page.name(), ink.name(), selected.name()));
}
} // namespace rustaaja
