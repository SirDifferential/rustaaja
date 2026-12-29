#pragma once
#include "app/rawedit.h"
#include "app/settings.h"
#include "project/files.h"
#include <QWidget>
class QLabel;
class QHBoxLayout;

class QStackedWidget;
namespace rustaaja {
class Picture;
class Preview : public QWidget {
    QLabel *pathLabel, *sizeLabel, *message;

    QStackedWidget *view;
    QHBoxLayout *formatRow;
    Picture *picture;
    void explain(const QString &reason);

  public:
    RawEdit *source;
    Preview();
    void addPrintPreview(QAction *action);
    void updateSize(qint64 bytes);
    void apply(const Settings &settings);
    void showFile(const ProjectFiles &files, const QString &path, Entry entry,
                  Documents *store = nullptr, bool manuscript = false, bool locked = true);
};
} // namespace rustaaja
