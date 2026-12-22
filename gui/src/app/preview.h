#pragma once
#include "app/settings.h"
#include "project/files.h"
#include <QWidget>
class QLabel;
class QPlainTextEdit;
class QStackedWidget;
namespace rustaaja {
class Picture;
class Preview : public QWidget {
    QLabel *pathLabel, *sizeLabel, *message;
    QPlainTextEdit *source;
    QStackedWidget *view;
    Picture *picture;
    void explain(const QString &reason);

  public:
    Preview();
    void apply(const Settings &settings);
    void showFile(const ProjectFiles &files, const QString &path, Entry entry);
};
} // namespace rustaaja
