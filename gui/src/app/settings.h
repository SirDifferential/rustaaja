#pragma once
#include <QColor>
#include <QFont>
#include <QStringList>

class QWidget;
namespace rustaaja {
struct Theme {
    QColor page{"#000000"}, ink{"#90C890"}, selection{"#304963"}, selected{"#B9DDB8"};
    QColor emphasis{"#304963"}, strong{"#59452D"}, epigraph{"#233B29"}, quotation{"#39334D"};
    QColor error{"#E35D6A"}, warning{"#E4C347"}, success{"#62B879"}, stale{"#989E9A"};
    void apply() const;
};
struct Settings {
    QString cli, family = "Sitka Text";
    int size = 14, gutter = 32, autosave = 120, undo = 10000, budget = 256;
    bool justify = false, wrap = true, amber = false;
    Theme theme() const;
    QFont font() const;
    static Settings load(QString &warning);
    bool saveChanges(const Settings &before) const;
    static QStringList recent();
    static bool remember(const QString &canonicalRoot);
    static bool clearRecent();
};
bool options(QWidget *parent, Settings &settings);
} // namespace rustaaja
