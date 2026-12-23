// BArch Armory: my World of Warcraft character next to the best of its spec, in a window of its own, the same on Linux and
// Windows. The pages are quickshell/armory, the work is agent/wow_armory.py.
//
//   barch-armory [raid|mm|solo|2v2|3v3|blitz[/steps|gear|shop|talents|patch]] [--grab file.png]
#include "appwindow.h"

#include <QCommandLineParser>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickWindow>

int main(int argc, char *argv[]) {
    QGuiApplication app(argc, argv);
    QGuiApplication::setApplicationName("BArch Armory");
    QGuiApplication::setApplicationVersion("0.1.0");
    QGuiApplication::setDesktopFileName("barch-armory");

    appwindow::prepare();
    if (appwindow::findRepo().isEmpty()) qWarning("the repo was not found above this program");

    QCommandLineParser args;
    args.addHelpOption();
    args.addVersionOption();
    args.addPositionalArgument("where", "Mode, or mode/tab: raid, mm, solo, 2v2, 3v3, blitz / steps, gear, shop, talents, patch.", "[where]");
    args.addOption({"grab", "Draw the window, save it as a picture and quit.", "file"});
    args.process(app);
    const QString where = args.positionalArguments().value(0);
    if (!args.isSet("grab") && appwindow::handOver("barch-armory", where)) return 0;

    QQmlApplicationEngine engine;
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.setInitialProperties({{"where", where}});
    engine.loadFromModule("BArch.ArmoryApp", "Main");
    auto *win = engine.rootObjects().isEmpty() ? nullptr : qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
    if (!win) return 1;
    appwindow::show(win, "barch-armory", args.value("grab"));
    return QGuiApplication::exec();
}
