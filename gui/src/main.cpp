#include "cli/client.h"
#include "version.h"
#include <QApplication>
#include <QCommandLineParser>
#include <QDir>
#include <QFileDialog>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

using namespace rustaaja;

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    app.setApplicationName("rustaaja");
    app.setApplicationVersion(QString("%1 (%2)").arg(version, revision));
    QCommandLineParser parser;
    parser.setApplicationDescription("Check a project with rustaaja-cli without changing it.");
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addOption({"cli", "Absolute path to rustaaja-cli.", "path"});
    parser.addPositionalArgument("project", "Project directory.", "[project]");
    parser.process(app);
    if (parser.positionalArguments().size() > 1)
        parser.showHelp(2);

    CliClient client(parser.value("cli"));
    QWidget window;
    window.setWindowTitle("rustaaja");
    window.setStyleSheet(
        "QWidget{background:#12191b;color:#e3efea;font-size:15px;}"
        "QLabel#title{font-size:26px;font-weight:600;}"
        "QLabel#detail{color:#a7bab6;}"
        "QPushButton{background:#233538;border-radius:6px;padding:10px 18px;}"
        "QPushButton:focus{border:2px solid #85dfb6;} QPushButton:hover{background:#315048;}"
        "QPushButton:disabled{color:#819592;} "
        "QPushButton#check:enabled{background:#91dfb6;color:#10271e;}");
    QVBoxLayout layout(&window);
    layout.setContentsMargins(32, 28, 32, 28);
    layout.setSpacing(14);
    QLabel title("Project check"), folder, detail, result;
    title.setObjectName("title");
    detail.setObjectName("detail");
    for (auto *label : {&title, &folder, &detail, &result}) {
        label->setTextFormat(Qt::PlainText);
        label->setWordWrap(true);
        layout.addWidget(label);
    }
    folder.setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout.addStretch();
    QHBoxLayout buttons;
    QPushButton choose("Choose folder…"), check("Check project");
    check.setObjectName("check");
    buttons.addWidget(&choose);
    buttons.addStretch();
    buttons.addWidget(&check);
    layout.addLayout(&buttons);
    QString root = parser.positionalArguments().value(0);
    quint64 current = 0;
    auto run = [&] {
        if (client.busy()) {
            client.cancel();
            return;
        }
        if (root.isEmpty())
            return;
        folder.setText(QDir(root).absolutePath());
        detail.setText("Reading project structure…");
        result.clear();
        choose.setEnabled(false);
        check.setEnabled(true);
        check.setText("Cancel");
        current = client.start({root, {"tree"}});
    };
    QObject::connect(&choose, &QPushButton::clicked, &window, [&] {
        auto dir = QFileDialog::getExistingDirectory(&window, "Choose a project folder", root);
        if (!dir.isEmpty()) {
            root = dir;
            run();
        }
    });
    QObject::connect(&check, &QPushButton::clicked, &window, run);
    QObject::connect(&client, &CliClient::finished, &window, [&](const Result &r) {
        if (r.generation != current)
            return;
        check.setText("Check again");
        choose.setEnabled(true);
        int scenes = 0, active = 0;
        QString reason = r.message;
        for (const auto &event : r.events) {
            if (event["event"] == "tree_node" && event["kind"] == "scene") {
                ++scenes;
                if (event["effective_enabled"].toBool())
                    ++active;
            }
            if (event["event"] == "diagnostic" && event["severity"] == "error") {
                reason = event["code"].toString() + " · " + event["message"].toString();
                break;
            }
        }
        if (r.outcome == Outcome::Success) {
            detail.setText("Project structure loaded with rustaaja-cli · NDJSON v1");
            result.setText(QString("%1 of %2 registered scenes enabled").arg(active).arg(scenes));
        } else {
            detail.setText("Project check incomplete");
            result.setText(reason);
        }
    });
    folder.setText("Choose a folder containing book.toml.");
    detail.setText("Count registered and enabled scenes without changing the project.");
    check.setEnabled(false);
    window.resize(590, 280);
    window.show();
    run();
    return app.exec();
}
