// barch-saver (Windows): the lock screen of the Linux side (quickshell/lock/LockScreen.qml) as Windows' screensaver. Windows allows
// no other program in place of its own lock screen, so this one only draws: a key, a click or the mouse ends it, and the
// password is asked by Windows, which locked the session (ScreenSaverIsSecure). It never asks for one itself.
//
//   barch-saver.scr /s          what Windows runs (/p, the small preview, and /c, the settings: nothing)
//   barch-saver --on            makes it the screensaver: after five minutes, as hypridle, with the password; and no tips on Windows' lock screen
//   barch-saver --off           no screensaver
//   barch-saver --lock          now
//   barch-saver --grab out.png [--rest]    a picture of it (--rest: of the dim clock that comes after 30 s)
#include "appwindow.h"

#include <QCursor>
#include <QGuiApplication>
#include <QMouseEvent>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QFontDatabase>
#include <QDir>

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

namespace {

// any sign of someone ends it; the mouse only once it has really moved
class Wake : public QObject {
public:
    using QObject::QObject;
    bool eventFilter(QObject *, QEvent *e) override {
        switch (e->type()) {
        case QEvent::MouseMove:
            if ((static_cast<QMouseEvent *>(e)->globalPosition().toPoint() - m_from).manhattanLength() < 12) return false;
            [[fallthrough]];
        case QEvent::KeyPress:
        case QEvent::MouseButtonPress:
        case QEvent::Wheel:
        case QEvent::TouchBegin:
            QCoreApplication::quit();
            return true;
        default:
            return false;
        }
    }

private:
    QPoint m_from = QCursor::pos();
};

bool set(const wchar_t *key, const wchar_t *name, const std::wstring &v) {
    return RegSetKeyValueW(HKEY_CURRENT_USER, key, name, REG_SZ, v.c_str(), DWORD((v.size() + 1) * sizeof(wchar_t))) == ERROR_SUCCESS;
}
bool set(const wchar_t *key, const wchar_t *name, DWORD v) {
    return RegSetKeyValueW(HKEY_CURRENT_USER, key, name, REG_DWORD, &v, sizeof v) == ERROR_SUCCESS;
}

int turn(bool on) {
    constexpr UINT kKeep = SPIF_UPDATEINIFILE | SPIF_SENDCHANGE;
    constexpr const wchar_t *kDesktop = L"Control Panel\\Desktop";
    if (!on) return SystemParametersInfoW(SPI_SETSCREENSAVEACTIVE, FALSE, nullptr, kKeep)
                    && RegDeleteKeyValueW(HKEY_CURRENT_USER, kDesktop, L"SCRNSAVE.EXE") == ERROR_SUCCESS ? 0 : 1;
    const QString scr = QCoreApplication::applicationDirPath() + "/barch-saver.scr";
    if (!QFile::exists(scr)) return 1;
    constexpr const wchar_t *kTips = LR"(Software\Microsoft\Windows\CurrentVersion\ContentDeliveryManager)";
    bool ok = set(kDesktop, L"SCRNSAVE.EXE", QDir::toNativeSeparators(scr).toStdWString());
    ok &= bool(SystemParametersInfoW(SPI_SETSCREENSAVETIMEOUT, 300, nullptr, kKeep));
    ok &= bool(SystemParametersInfoW(SPI_SETSCREENSAVESECURE, TRUE, nullptr, kKeep));
    ok &= bool(SystemParametersInfoW(SPI_SETSCREENSAVEACTIVE, TRUE, nullptr, kKeep));
    ok &= set(kTips, L"RotatingLockScreenOverlayEnabled", 0) && set(kTips, L"SubscribedContent-338387Enabled", 0);
    return ok ? 0 : 1;
}

}  // namespace

int main(int argc, char *argv[]) {
    const QString what = argc > 1 ? QString::fromLocal8Bit(argv[1]).toLower() : QString();
    // as Windows starts it by itself, so that it locks: a saver started by hand would only draw
    if (what == "--lock") {
        DefWindowProcW(GetDesktopWindow(), WM_SYSCOMMAND, SC_SCREENSAVE, 0);
        return 0;
    }
    const bool grab = what == "--grab" && argc > 2;
    if (what.startsWith("/p") || what.startsWith("/c") || what.startsWith("-p") || what.startsWith("-c")) return 0;

    QGuiApplication app(argc, argv);
    QGuiApplication::setApplicationName("BArch Saver");
    if (what == "--on" || what == "--off") return turn(what == "--on");
    if (what != "/s" && !grab) return 2;

    appwindow::prepare();
    QFontDatabase::addApplicationFont(":/fonts/MonaspiceNeNerdFont-Bold.otf");          // the digits
    appwindow::findRepo();

    QQmlApplicationEngine engine;
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.setInitialProperties({{"picture", grab}, {"resting", QCoreApplication::arguments().contains("--rest")}});
    engine.loadFromModule("BArch.Saver", "Main");
    const auto windows = QGuiApplication::allWindows();
    if (windows.isEmpty()) return 1;
    if (grab) {
        appwindow::show(qobject_cast<QQuickWindow *>(windows.first()), "barch-saver", QString::fromLocal8Bit(argv[2]));
        return QGuiApplication::exec();
    }
    for (QWindow *w : windows)          // no Vulkan: it ends, and Windows shows its own lock screen
        QObject::connect(qobject_cast<QQuickWindow *>(w), &QQuickWindow::sceneGraphError, &app, [] { QCoreApplication::exit(2); });
    Wake wake;
    app.installEventFilter(&wake);
    return QGuiApplication::exec();
}
