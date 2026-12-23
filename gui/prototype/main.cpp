#include "editor.h"
#include <QApplication>
#include <QLabel>
#include <QToolBar>
#include <QVBoxLayout>

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    probe::Buffer buf(probe::sample);
    QWidget w;
    w.setWindowTitle("Rustaaja · Editor experiment");
    w.setStyleSheet("QWidget{background:#161c20;color:#bfdbcc} QToolButton{padding:7px;} "
                    "QToolButton:hover,QToolButton:checked{background:#25453c;}");
    QVBoxLayout layout(&w);
    QToolBar actions;
    probe::Editor editor;
    QLabel feedback("In-memory sample · No project files are written");
    layout.addWidget(&actions);
    layout.addWidget(&editor, 1);
    layout.addWidget(&feedback);
    QObject::connect(&editor, &probe::Editor::notice, &feedback, &QLabel::setText);
    auto raw = actions.addAction("Raw");
    raw->setCheckable(true);
    QObject::connect(raw, &QAction::triggered, [&](bool on) {
        if (!editor.attach(buf, on))
            raw->setChecked(editor.raw());
    });
    actions.addAction("Emphasis", [&] { editor.toggle("emphasis"); });
    actions.addAction("Strong", [&] { editor.toggle("strong"); });
    actions.addAction("Epigraph", [&] { editor.blockStyle(); });
    auto justify = actions.addAction("Justify");
    justify->setCheckable(true);
    QObject::connect(justify, &QAction::triggered, &editor, &probe::Editor::justify);
    actions.addAction("Undo", [&] { editor.history(); });
    actions.addAction("Redo", [&] { editor.history(true); });
    editor.attach(buf);
    w.resize(850, 640);
    w.show();
    editor.setFocus();
    return app.exec();
}
