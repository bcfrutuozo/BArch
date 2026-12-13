// BArch Control: one window that controls the machine, on Linux and Windows. Drawn with Vulkan on both.
//
//   barch-control [--page torrents/overview] [--grab file.png]    --grab: draw, save a picture, quit
#include <QCommandLineParser>
#include <QDebug>
#include <QFont>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QSGRendererInterface>
#include <QTimer>

int main(int argc, char *argv[]) {
    QGuiApplication app(argc, argv);
    QGuiApplication::setApplicationName("BArch Control");
    QGuiApplication::setApplicationVersion("0.1.0");
    QGuiApplication::setDesktopFileName("barch-control");

    // Vulkan everywhere, no fallback to another API: a machine without it says so (sceneGraphError)
    QQuickWindow::setGraphicsApi(QSGRendererInterface::Vulkan);
    QQuickStyle::setStyle("Basic");          // the controls bring their own look

#ifdef Q_OS_WIN
    for (const char *f : {":/fonts/SymbolsNerdFont-Regular.ttf", ":/fonts/JetBrainsMonoNerdFont-Regular.ttf"})
        if (QFontDatabase::addApplicationFont(f) < 0) qWarning() << "font not loaded:" << f;
    QFont::insertSubstitutions("SF Pro Text", {"Segoe UI Variable Text", "Segoe UI"});
#endif

    QCommandLineParser args;
    args.addHelpOption();
    args.addVersionOption();
    args.addOption({"page", "Page to open: torrents/overview, torrents/sources, torrents/torrents, house/nas, house/firewalls, house/history, machine/psu, machine/lighting, machine/screen, machine/keys.", "page"});
    args.addOption({"grab", "Draw the window, save it as a picture and quit.", "file"});
    args.process(app);

    QQmlApplicationEngine engine;
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.setInitialProperties({{"startPage", args.value("page")}});
    engine.loadFromModule("BArch.Control", "Main");
    if (engine.rootObjects().isEmpty()) return 1;

    auto *win = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
    if (!win) return 1;
    QObject::connect(win, &QQuickWindow::sceneGraphError, &app, [](QQuickWindow::SceneGraphError, const QString &m) {
        qCritical().noquote() << "BArch Control needs Vulkan:" << m;
        QCoreApplication::exit(2);
    });
    QObject::connect(win, &QQuickWindow::sceneGraphInitialized, &app, [win] {
        qInfo() << "graphics api:" << win->rendererInterface()->graphicsApi();
    }, Qt::DirectConnection);

    if (args.isSet("grab"))
        QTimer::singleShot(4000, win, [&] { QCoreApplication::exit(win->grabWindow().save(args.value("grab")) ? 0 : 3); });
    return QGuiApplication::exec();
}
