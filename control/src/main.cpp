// BArch Control: one window that controls the machine, on Linux and Windows. Drawn with Vulkan on both.
//
//   barch-control [--page torrents/overview] [--grab file.png]    --grab: draw, save a picture, quit
//
// One window: started again, it hands the page to the one that is open and ends.
#include "settingsync.h"

#include <QCommandLineParser>
#include <QDir>
#include <QFile>
#include <QDebug>
#include <QFont>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QLocalServer>
#include <QLocalSocket>
#include <QProcess>
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QSGRendererInterface>
#include <QTimer>

// what was changed on the other system, and what is changed here, also while barch-lightsd is off (settingsync.h)
struct Synced {
    Synced() { settingsync::run(); }
    ~Synced() { settingsync::run(); }
};

// the open window's name: a socket in the session's folder, a pipe of this user on Windows
static QString instanceName() {
#ifdef Q_OS_WIN
    return "barch-control-" + qEnvironmentVariable("USERNAME");
#else
    return qEnvironmentVariable("XDG_RUNTIME_DIR", "/tmp") + "/barch-control.sock";
#endif
}

static bool handOver(const QString &page) {
    QLocalSocket s;
    s.connectToServer(instanceName());
    if (!s.waitForConnected(300)) return false;
    s.write(page.toUtf8() + '\n');
    s.waitForBytesWritten(1000);
    return s.waitForReadyRead(3000);
}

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

    // the sections run the repo's scripts (video.py, books.py, barch): this program runs from
    // <repo>/control/build/<preset>[/dist]
    QDir d(QCoreApplication::applicationDirPath());
    for (int i = 0; i < 5; ++i) {
        const QString video = d.absoluteFilePath("quickshell/.config/quickshell/video/video.py");
        if (QFile::exists(video)) {
            qputenv("BARCH_REPO", d.absolutePath().toUtf8());
            if (!qEnvironmentVariableIsSet("BARCH_VIDEO_PY")) qputenv("BARCH_VIDEO_PY", QDir::toNativeSeparators(video).toUtf8());
            break;
        }
        if (!d.cdUp()) break;
    }

    QCommandLineParser args;
    args.addHelpOption();
    args.addVersionOption();
    args.addOption({"page", "Page to open: section, or section/page (system, hypr, machine, look, packages, backup, house, torrents, music, video, books; their pages are in qml/Main.qml).", "page"});
    args.addOption({"grab", "Draw the window, save it as a picture and quit.", "file"});
    args.process(app);

    if (!args.isSet("grab") && handOver(args.value("page"))) return 0;

    const Synced synced;          // before the engine, so it ends after it: the models write what is pending as they go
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

    QLocalServer server;
    if (!args.isSet("grab")) {
        QLocalServer::removeServer(instanceName());          // left by a crash: a live one would have answered
        server.setSocketOptions(QLocalServer::UserAccessOption);
        QObject::connect(&server, &QLocalServer::newConnection, win, [&server, win] {
            QLocalSocket *s = server.nextPendingConnection();
            QObject::connect(s, &QLocalSocket::disconnected, s, &QObject::deleteLater);
            QObject::connect(s, &QLocalSocket::readyRead, win, [s, win] {
                if (!s->canReadLine()) return;
                QMetaObject::invokeMethod(win, "summon", Q_ARG(QVariant, QString::fromUtf8(s->readLine()).trimmed()));
                s->write("ok\n");
                s->flush();
#ifdef Q_OS_LINUX
                // Hyprland does not let a window ask for the focus by itself
                if (qEnvironmentVariableIsSet("HYPRLAND_INSTANCE_SIGNATURE"))
                    QProcess::startDetached("sh", {"-c", "hyprctl dispatch \"$1\" >/dev/null 2>&1", "sh", "hl.dsp.focus({ window = \"class:^(barch-control)$\" })"});
#endif
            });
        });
        if (!server.listen(instanceName())) qWarning() << "no single instance:" << server.errorString();
    }

    if (args.isSet("grab"))
        QTimer::singleShot(4000, win, [&] { QCoreApplication::exit(win->grabWindow().save(args.value("grab")) ? 0 : 3); });
    return QGuiApplication::exec();
}
