#include "appwindow.h"

#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFont>
#include <QFontDatabase>
#include <QLocalServer>
#include <QLocalSocket>
#include <QProcess>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QSGRendererInterface>
#include <QTimer>

namespace appwindow {

// the open window's name: a socket in the session's folder, a pipe of this user on Windows
static QString instanceName(const QString &app) {
#ifdef Q_OS_WIN
    return app + '-' + qEnvironmentVariable("USERNAME");
#else
    return qEnvironmentVariable("XDG_RUNTIME_DIR", "/tmp") + '/' + app + ".sock";
#endif
}

void prepare() {
    // Vulkan everywhere, no fallback to another API: a machine without it says so (sceneGraphError)
    QQuickWindow::setGraphicsApi(QSGRendererInterface::Vulkan);
    QQuickStyle::setStyle("Basic");          // the controls bring their own look
#ifdef Q_OS_WIN
    for (const char *f : {":/fonts/SymbolsNerdFont-Regular.ttf", ":/fonts/JetBrainsMonoNerdFont-Regular.ttf"})
        if (QFontDatabase::addApplicationFont(f) < 0) qWarning() << "font not loaded:" << f;
    QFont::insertSubstitutions("SF Pro Text", {"Segoe UI Variable Text", "Segoe UI"});
#endif
}

QString findRepo() {
    QDir d(QCoreApplication::applicationDirPath());
    for (int i = 0; i < 5; ++i) {
        if (QFile::exists(d.absoluteFilePath("quickshell/.config/quickshell/ui/Ui.qml"))) {
            qputenv("BARCH_REPO", d.absolutePath().toUtf8());
            return d.absolutePath();
        }
        if (!d.cdUp()) break;
    }
    return {};
}

bool handOver(const QString &app, const QString &where) {
    QLocalSocket s;
    s.connectToServer(instanceName(app));
    if (!s.waitForConnected(300)) return false;
    s.write(where.toUtf8() + '\n');
    s.waitForBytesWritten(1000);
    return s.waitForReadyRead(3000);
}

void show(QQuickWindow *win, const QString &app, const QString &grab) {
    QObject::connect(win, &QQuickWindow::sceneGraphError, win, [app](QQuickWindow::SceneGraphError, const QString &m) {
        qCritical().noquote() << app << "needs Vulkan:" << m;
        QCoreApplication::exit(2);
    });
    QObject::connect(win, &QQuickWindow::sceneGraphInitialized, win, [win] {
        qInfo() << "graphics api:" << win->rendererInterface()->graphicsApi();
    }, Qt::DirectConnection);

    if (!grab.isEmpty()) {
        // four seconds, and longer while a window that has a `ready` says it is not
        auto *timer = new QTimer(win);
        QObject::connect(timer, &QTimer::timeout, win, [win, grab, timer, n = 0]() mutable {
            const QVariant ready = win->property("ready");
            if (++n < 4 || (n < 30 && ready.isValid() && !ready.toBool())) return;
            timer->stop();
            QTimer::singleShot(ready.isValid() ? 1500 : 0, win, [win, grab] { QCoreApplication::exit(win->grabWindow().save(grab) ? 0 : 3); });          // the pictures
        });
        timer->start(1000);
        return;
    }
    auto *server = new QLocalServer(win);
    QLocalServer::removeServer(instanceName(app));          // left by a crash: a live one would have answered
    server->setSocketOptions(QLocalServer::UserAccessOption);
    QObject::connect(server, &QLocalServer::newConnection, win, [server, win, app] {
        QLocalSocket *s = server->nextPendingConnection();
        QObject::connect(s, &QLocalSocket::disconnected, s, &QObject::deleteLater);
        QObject::connect(s, &QLocalSocket::readyRead, win, [s, win, app] {
            if (!s->canReadLine()) return;
            QMetaObject::invokeMethod(win, "summon", Q_ARG(QVariant, QString::fromUtf8(s->readLine()).trimmed()));
            s->write("ok\n");
            s->flush();
#ifdef Q_OS_LINUX
            // Hyprland does not let a window ask for the focus by itself
            if (qEnvironmentVariableIsSet("HYPRLAND_INSTANCE_SIGNATURE"))
                QProcess::startDetached("sh", {"-c", "hyprctl dispatch \"$1\" >/dev/null 2>&1", "sh", "hl.dsp.focus({ window = \"class:^(" + app + ")$\" })"});
#endif
        });
    });
    if (!server->listen(instanceName(app))) qWarning() << "no single instance:" << server->errorString();
}

}  // namespace appwindow
