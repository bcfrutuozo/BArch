// BArch Control: one window that controls the machine, on Linux and Windows. Drawn with Vulkan on both.
//
//   barch-control [--page torrents/overview] [--grab file.png]    --grab: draw, save a picture, quit
//
// One window: started again, it hands the page to the one that is open and ends.
#include "appwindow.h"
#include "settingsync.h"

#include <QCommandLineParser>
#include <QDir>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQuickWindow>

// what was changed on the other system, and what is changed here, also while barch-lightsd is off (settingsync.h)
struct Synced {
    Synced() { settingsync::run(); }
    ~Synced() { settingsync::run(); }
};

int main(int argc, char *argv[]) {
    QGuiApplication app(argc, argv);
    QGuiApplication::setApplicationName("BArch Control");
    QGuiApplication::setApplicationVersion("0.1.0");
    QGuiApplication::setDesktopFileName("barch-control");
#ifdef Q_OS_WIN
    QGuiApplication::setWindowIcon(QIcon(":/icons/barch-control.ico"));
#endif

    appwindow::prepare();
    // the sections run the repo's scripts (video.py, books.py, barch)
    if (const QString repo = appwindow::findRepo(); !repo.isEmpty() && !qEnvironmentVariableIsSet("BARCH_VIDEO_PY"))
        qputenv("BARCH_VIDEO_PY", QDir::toNativeSeparators(repo + "/quickshell/.config/quickshell/video/video.py").toUtf8());

    QCommandLineParser args;
    args.addHelpOption();
    args.addVersionOption();
    args.addOption({"page", "Page to open: section, or section/page (system, hypr, machine, look, packages, backup, house, torrents, music, video, books; their pages are in qml/sections.js).", "page"});
    args.addOption({"find", "Text to start the sidebar's search with.", "text"});
    args.addOption({"mouse", "Where the pointer is in that picture: places in turn, clicked when they end in \"!\" (\"300,60! 200,400\").", "places"});
    args.addOption({"grab", "Draw the window, save it as a picture and quit.", "file"});
    args.process(app);

    if (!args.isSet("grab") && appwindow::handOver("barch-control", args.value("page"))) return 0;

    const Synced synced;          // before the engine, so it ends after it: the models write what is pending as they go
    QQmlApplicationEngine engine;
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.setInitialProperties({{"startPage", args.value("page")}, {"startFind", args.value("find")}});
    engine.loadFromModule("BArch.Control", "Main");
    if (engine.rootObjects().isEmpty()) return 1;

    auto *win = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
    if (!win) return 1;
    appwindow::show(win, "barch-control", args.value("grab"), args.value("mouse"));
    return QGuiApplication::exec();
}
