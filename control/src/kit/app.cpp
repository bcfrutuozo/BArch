#include "app.h"
#include "appwindow.h"
#include "sys.h"

#include <QCommandLineParser>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QUrl>

namespace kit {

int run(int argc, char *argv[], const App &a) {
    QGuiApplication app(argc, argv);
    QGuiApplication::setApplicationName(a.name);
    QGuiApplication::setApplicationVersion("0.1.0");
    QGuiApplication::setDesktopFileName(a.id);
    appwindow::prepare();
    if (appwindow::findRepo().isEmpty()) qWarning("the repo was not found above this program");
    Keep::name(QString(a.id).mid(6));
    if (a.command) if (const int code = a.command(QCoreApplication::arguments().mid(1)); code >= 0) return code;

    QCommandLineParser args;
    args.addHelpOption();
    args.addVersionOption();
    args.addPositionalArgument("where", a.where, "[where]");
    args.addOption({"grab", "Draw the window, save it as a picture and quit.", "file"});
    args.addOption({"size", "The window's size, such as 1200x800.", "size"});
    args.addOption({"mouse", "Where the pointer is in the picture: \"300,60! 200,400\", ! to click.", "places"});
    args.process(app);
    QString where = args.positionalArguments().value(0);
    if (where.startsWith("file://")) where = QUrl(where).toLocalFile();
    if (a.file && !where.isEmpty()) where = QDir::cleanPath(QFileInfo(where).absoluteFilePath());
    if (!args.isSet("grab") && appwindow::handOver(a.id, where)) return 0;

    QQmlApplicationEngine engine;
    if (a.ready) a.ready(engine);
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.setInitialProperties({{"where", where}});
    engine.loadFromModule(a.uri, "Main");
    auto *win = engine.rootObjects().isEmpty() ? nullptr : qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
    if (!win) return 1;
    const QStringList size = args.value("size").split('x');
    if (size.size() == 2) win->resize(size[0].toInt(), size[1].toInt());
    appwindow::show(win, a.id, args.value("grab"), args.value("mouse"));
    return QGuiApplication::exec();
}

}  // namespace kit
