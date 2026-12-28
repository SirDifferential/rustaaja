#include "app/window.h"
#include "app/diagnostics.h"
#include "crash.h"
#include "version.h"
#include <QApplication>
#include <QCommandLineParser>
#include <QFileInfo>
#include <QIcon>
#include <QStyleFactory>
using namespace rustaaja;

int main(int argc, char **argv) {
    crash_install(version, revision, qVersion());
    QApplication app(argc, argv);
    app.setOrganizationName("rustaaja");
    app.setApplicationName("rustaaja");
    app.setApplicationDisplayName("Rustaaja");
    // KWin also accepts the absolute path stem of a build-local desktop entry.
    const auto localEntry = app.applicationDirPath() + "/rustaaja";
    const auto desktops = qEnvironmentVariable("XDG_CURRENT_DESKTOP").split(':');
    if (app.platformName().startsWith("wayland") && desktops.contains("KDE", Qt::CaseInsensitive) &&
        QFileInfo::exists(localEntry + ".desktop"))
        app.setDesktopFileName(localEntry);
    else
        app.setDesktopFileName("rustaaja");
    app.setWindowIcon(QIcon(":/favicon.ico"));
    app.setApplicationVersion(QString("%1 (%2)").arg(version, revision));
    QCommandLineParser parser;
    parser.setApplicationDescription("Open a Rustaaja project in a separate window.");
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
    diagnostics(&window, true);
    return app.exec();
}
