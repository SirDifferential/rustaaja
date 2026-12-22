#include "app/window.h"
#include "version.h"
#include <QApplication>
#include <QCommandLineParser>
#include <QStyleFactory>
using namespace rustaaja;

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    app.setOrganizationName("rustaaja");
    app.setApplicationName("rustaaja");
    app.setApplicationVersion(QString("%1 (%2)").arg(version, revision));
    QCommandLineParser parser;
    parser.setApplicationDescription("Open a rustaaja project in a separate window.");
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addOption({"cli", "Absolute path to rustaaja-cli for this session.", "path"});
    parser.addOption({"new", "Create a project in the specified empty or new folder."});
    parser.addPositionalArgument("project", "Project directory.", "[project]");
    parser.process(app);
    auto args = parser.positionalArguments();
    if (args.size() > 1 || (parser.isSet("new") && args.isEmpty()))
        parser.showHelp(2);
    app.setStyle(QStyleFactory::create("Fusion"));
    Window window(parser.value("cli"));
    if (!args.isEmpty() && !window.openProject(args.first(), parser.isSet("new")))
        return 1;
    window.show();
    return app.exec();
}
