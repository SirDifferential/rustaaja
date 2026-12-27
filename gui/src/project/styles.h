#pragma once
#include "project/documents.h"
#include <QColor>
namespace rustaaja {
struct EditorHighlight {
    static constexpr int defaultOpacity = 70;
    QColor color;
    int opacity = defaultOpacity;
    std::optional<bool> indent;
    bool operator==(const EditorHighlight &) const = default;
    QColor base(const QString &tag, bool light) const;
    QColor background(const QString &tag, QColor page) const;
};
struct Style {
    QString name;
    bool block = false, lines = false;
    QColor color;
    int opacity = EditorHighlight::defaultOpacity;
    bool indent = !block;
};
struct Reference {
    QString path;
    int line, offset;
};
struct StylePlan {
    QString error;
    QStringList warnings;
    QList<Reference> references;
    QMap<QString, Source> originals;
    QMap<QString, quint64> revisions;
    QMap<QString, QByteArray> changes;
    QStringList history;
    QMap<QString, Entry> inventory;
    void prepare(const ProjectFiles &files, Documents &docs, QString previous, const Style &style,
                 bool definitions = true);
    QString commit(const ProjectFiles &files, Documents &docs) const;
};
QMap<QString, Style> styles(const ProjectFiles &files, Documents &docs, QString &error);
QMap<QString, EditorHighlight> editorColors(const ProjectFiles &files, QString &error);
} // namespace rustaaja
