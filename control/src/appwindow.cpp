#include "appwindow.h"

#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFont>
#include <QFontDatabase>
#include <QLocalServer>
#include <QLocalSocket>
#include <QMouseEvent>
#include <QProcess>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QSGRendererInterface>
#include <QTimer>

#ifdef Q_OS_WIN
#define NOMINMAX
#include <windows.h>
#endif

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
    for (const char *f : {":/fonts/SymbolsNerdFont-Regular.ttf", ":/fonts/MonaspiceNeNerdFont-Regular.otf"})
        if (QFontDatabase::addApplicationFont(f) < 0) qWarning() << "font not loaded:" << f;
    QFont::insertSubstitutions("Noto Sans", {"Segoe UI Variable Text", "Segoe UI"});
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
#ifdef Q_OS_WIN
    AllowSetForegroundWindow(ASFW_ANY);          // only this program, just started, may come to the front: the open window takes its turn
#endif
    s.write(where.toUtf8() + '\n');
    s.waitForBytesWritten(1000);
    return s.waitForReadyRead(3000);
}

// the pointer of a picture, off screen: away from the window unless a place was asked for
static void point(QQuickWindow *win, const QString &place) {
    const QStringList at = QString(place).remove(QRegularExpression("[!\\[\\]]")).split(',');
    const QPointF p = at.size() == 2 ? QPointF(at[0].toDouble(), at[1].toDouble()) : QPointF(-10, -10);
    const auto send = [&](QEvent::Type type, Qt::MouseButton button, Qt::MouseButtons held) {
        QMouseEvent e(type, p, win->mapToGlobal(p), button, held, Qt::NoModifier);
        QCoreApplication::sendEvent(win, &e);
    };
    if (place.endsWith(']')) {                    // the end of a drag that began at a place with [
        send(QEvent::MouseMove, Qt::NoButton, Qt::LeftButton);
        send(QEvent::MouseButtonRelease, Qt::LeftButton, Qt::NoButton);
        return;
    }
    send(QEvent::MouseMove, Qt::NoButton, Qt::NoButton);
    if (place.endsWith('[')) send(QEvent::MouseButtonPress, Qt::LeftButton, Qt::LeftButton);
    if (!place.endsWith('!')) return;
    send(QEvent::MouseButtonPress, Qt::LeftButton, Qt::LeftButton);
    send(QEvent::MouseButtonRelease, Qt::LeftButton, Qt::NoButton);
}

void show(QQuickWindow *win, const QString &app, const QString &grab, const QString &mouse) {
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
        QObject::connect(timer, &QTimer::timeout, win, [win, grab, mouse, timer, n = 0]() mutable {
            const QVariant ready = win->property("ready");
            if (++n < 4 || (n < 30 && ready.isValid() && !ready.toBool())) return;
            timer->stop();
            const QStringList places = mouse.split(' ', Qt::SkipEmptyParts);
            point(win, places.value(0));
            for (int i = 1; i < places.size(); ++i) QTimer::singleShot(i * 700, win, [win, place = places[i]] { point(win, place); });
            const int wait = places.isEmpty() ? 0 : places.size() * 700 + 2000;          // a tooltip may have to be read first
            QTimer::singleShot((ready.isValid() ? 1500 : 0) + wait, win, [win, grab] { QCoreApplication::exit(win->grabWindow().save(grab) ? 0 : 3); });          // the pictures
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
            if (qEnvironmentVariableIsSet("HYPRLAND_INSTANCE_SIGNATURE") && !win->property("quiet").toBool())          // quiet: it must not take it
                QProcess::startDetached("sh", {"-c", "hyprctl dispatch \"$1\" >/dev/null 2>&1", "sh", "hl.dsp.focus({ window = \"class:^(" + app + ")$\" })"});
#endif
        });
    });
    if (!server->listen(instanceName(app))) qWarning() << "no single instance:" << server->errorString();
}

}  // namespace appwindow
