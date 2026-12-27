#pragma once
#include <QColor>
#include <QFont>
#include <QStringList>

class QWidget;
namespace rustaaja {
enum class Scheme { Green, Amber, Light, Dark };
struct Theme {
    Scheme scheme = Scheme::Green;
    QColor page{"#000000"}, ink{"#90C890"}, selection{"#304963"}, selected{"#B9DDB8"};
    QColor window{"#151b19"}, text{"#d4dfd8"}, base{"#0d1210"}, alternate{"#1a231e"};
    QColor button{"#23302b"}, control{"#26362e"}, border{"#354c3e"}, hover{"#304039"};
    QColor muted{"#a0b1a6"}, primaryText{"#0a1a0e"}, focus{"#93b7de"}, divider{"#29372f"};
    QColor part{"#efbc85"}, chapter{"#91c9ef"}, dim{"#95a099"};
    QColor error{"#E35D6A"}, warning{"#E4C347"}, success{"#62B879"}, stale{"#989E9A"};
    void apply() const;
};
struct Settings {
    QString cli, family = "Sitka Text";
    int zoomSteps = 0;
    int size = 14, gutter = 32, autosave = 120, undo = 10000, budget = 256;
    bool justify = false, wrap = true;
    Scheme scheme = Scheme::Green;
    Theme theme() const;
    QFont font() const;
    static Settings load(QString &warning);
    bool saveChanges(const Settings &before) const;
    static QStringList recent();
    static bool remember(const QString &canonicalRoot);
    static bool clearRecent();
};
class ProjectDictionary;
bool options(QWidget *parent, Settings &settings, ProjectDictionary *project = nullptr);
} // namespace rustaaja
