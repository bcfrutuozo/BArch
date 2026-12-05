// barch-claude (Windows): the Claude plan's usage in the tray, as the bar's robot shows it on Linux
// (quickshell/claude/ClaudeUsage.qml). The icon is the same robot, in the taskbar's ink, Fluent's caution yellow from
// 70 % and its critical red from 90 % (of any limit), the five-hour window in its tooltip; a click opens the panel
// (qml/claude/Panel.qml) with each limit, when it resets, the plan and where the week went. Every five minutes, and on
// open when the last answer is older than a minute. Unlike the bar, the panel is Windows 11's own look (look.h): a
// flyout over the tray in the system's mode and accent, Segoe UI Variable.
//
//   barch-claude          with one already running, opens its panel
#include "look.h"
#include "model.h"
#include "usage.h"

#include <QAction>
#include <QDateTime>
#include <QDir>
#include <QApplication>
#include <QFontDatabase>
#include <QMenu>
#include <QPainter>
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QSettings>
#include <QSystemTrayIcon>
#include <QTimer>

#include <algorithm>
#include <functional>

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <shellscalingapi.h>

namespace {

constexpr const wchar_t *kClass = L"BArchClaudeSignal";
constexpr const char *kRun = R"(HKEY_CURRENT_USER\Software\Microsoft\Windows\CurrentVersion\Run)";
constexpr const char *kRunName = "BArchClaude";

// the bar's robot: in the taskbar's ink, yellow from 70 % and red from 90 % of any limit; faded without an answer
QIcon drawIcon(const QVariantMap &u, bool ok) {
    const int lv = claude::level(u["worst"].toDouble());
    const bool dark = !SystemLook::lightTaskbar();
    QColor ink = lv == 2 ? SystemLook::critical(dark) : lv == 1 ? SystemLook::caution(dark) : QColor(dark ? "#ffffff" : "#1b1b1b");
    if (!ok) ink.setAlphaF(0.45);
    const QString robot = QString::fromUcs4(U"\U000F06A9");
    QIcon icon;
    for (int size : {16, 20, 24, 32, 40, 48, 64}) {
        QPixmap pm(size, size);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setRenderHint(QPainter::TextAntialiasing);
        QFont f("Symbols Nerd Font");
        f.setPixelSize(qRound(size * 0.92));
        p.setFont(f);
        p.setPen(ink);
        p.drawText(pm.rect(), Qt::AlignCenter, robot);
        p.end();
        icon.addPixmap(pm);
    }
    return icon;
}

QString remaining(const QVariantMap &l, double checkedAt) {
    if (!l["resets_in_s"].isValid()) return {};
    const qint64 s = std::max<qint64>(0, l["resets_in_s"].toLongLong() - (QDateTime::currentMSecsSinceEpoch() - checkedAt) / 1000);
    if (s < 3600) return QString("resets in %1 min").arg(std::max<qint64>(1, s / 60));
    if (s < 36 * 3600) return QString("resets in %1 h %2 min").arg(s / 3600).arg((s % 3600) / 60);
    return "resets " + QDateTime::currentDateTime().addSecs(s).toString("ddd HH:mm");
}

QString tooltip(const UsageModel &m) {
    const QVariantMap u = m.usage();
    if (!u.contains("session")) return m.loaded() ? "Claude: " + m.error() : "Claude: reading…";
    const QVariantMap s = u["session"].toMap(), w = u["week"].toMap();
    QString t = QString("Claude %1\nSession %2 % · %3").arg(u["plan"].toMap()["label"].toString())
                    .arg(qRound(s["percent"].toDouble())).arg(remaining(s, m.checkedAt()));
    if (!w.isEmpty()) t += QString("\nWeek %1 %").arg(qRound(w["percent"].toDouble()));
    if (!m.error().isEmpty()) t += "\n(last answer; now: " + m.error() + ")";
    return t.left(127);
}

}  // namespace

int main(int argc, char *argv[]) {
    // one running: a second start only tells it to open its panel
    const HANDLE mutex = CreateMutexW(nullptr, TRUE, L"Local\\BArchClaude");
    if (!mutex || GetLastError() == ERROR_ALREADY_EXISTS) {
        if (const HWND other = FindWindowW(kClass, nullptr)) PostMessageW(other, WM_APP + 1, 0, 0);
        return 0;
    }

    QApplication app(argc, argv);
    QApplication::setApplicationName("BArch Claude");
    QApplication::setQuitOnLastWindowClosed(false);
    QQuickWindow::setGraphicsApi(QSGRendererInterface::Vulkan);          // as BArch Control
    QQuickStyle::setStyle("Basic");
    QFontDatabase::addApplicationFont(":/fonts/SymbolsNerdFont-Regular.ttf");          // the robot

    UsageModel model;
    SystemLook look;
    QQmlApplicationEngine engine;
    engine.setInitialProperties({{"model", QVariant::fromValue(&model)}, {"look", QVariant::fromValue(&look)}});
    engine.loadFromModule("BArch.Claude", "Panel");
    if (engine.rootObjects().isEmpty()) return 1;
    auto *panel = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
    if (!panel) return 1;
    look.dress(panel);

    QSystemTrayIcon tray;
    QMenu menu;
    QAction *refresh = menu.addAction("Refresh");
    QAction *startup = menu.addAction("Start with Windows");
    startup->setCheckable(true);
    menu.addSeparator();
    QAction *quit = menu.addAction("Quit");
    tray.setContextMenu(&menu);

    QSettings run(kRun, QSettings::NativeFormat);
    const QString self = '"' + QDir::toNativeSeparators(QApplication::applicationFilePath()) + '"';
    QSettings state(QSettings::UserScope, "BArch", "Claude");
    if (!state.value("seen").toBool()) {          // the first run registers it at logon, as barch-theme does
        run.setValue(kRunName, self);
        state.setValue("seen", true);
    }
    startup->setChecked(run.contains(kRunName));
    QObject::connect(startup, &QAction::toggled, [&](bool on) { on ? run.setValue(kRunName, self) : run.remove(kRunName); });
    QObject::connect(refresh, &QAction::triggered, [&] { model.refresh(true); });
    QObject::connect(quit, &QAction::triggered, &app, &QApplication::quit);

    const auto paint = [&] {
        tray.setIcon(drawIcon(model.usage(), model.usage().contains("session") && model.error().isEmpty()));
        tray.setToolTip(tooltip(model));
    };
    QObject::connect(&model, &UsageModel::changed, paint);

    // the panel: 12 px above the taskbar like Windows' flyouts, over the icon; it goes away when it loses the focus.
    // Placed in physical pixels from what Windows says, not from Qt's tray geometry and screens: after a monitor slept
    // and woke those were stale, and the panel opened in the middle of the screen (2026-12-03).
    qint64 hiddenAt = 0;
    POINT anchor{};
    const auto place = [&] {
        const HMONITOR mon = MonitorFromPoint(anchor, MONITOR_DEFAULTTOPRIMARY);
        MONITORINFO mi{};
        mi.cbSize = sizeof mi;
        GetMonitorInfoW(mon, &mi);
        UINT dpi = 96, dpiY = 96;
        GetDpiForMonitor(mon, MDT_EFFECTIVE_DPI, &dpi, &dpiY);
        const double s = dpi / 96.0;
        const int w = int(panel->width() * s + 0.5), h = int(panel->height() * s + 0.5), gap = int(12 * s + 0.5);
        const RECT a = mi.rcWork;
        const int x = std::clamp(int(anchor.x) - w / 2, int(a.left) + gap, std::max(int(a.left) + gap, int(a.right) - w - gap));
        const int y = anchor.y > (a.top + a.bottom) / 2 ? a.bottom - h - gap : a.top + gap;
        SetWindowPos(reinterpret_cast<HWND>(panel->winId()), nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    };
    // its height comes with the answer: it grows upwards from the icon
    QObject::connect(panel, &QWindow::heightChanged, [&] { if (panel->isVisible()) place(); });
    QObject::connect(panel, &QWindow::activeChanged, [&] {
        if (!panel->isActive() && panel->isVisible()) {
            panel->hide();
            hiddenAt = QDateTime::currentMSecsSinceEpoch();
        }
    });
    // anchored where the icon was clicked; opened by a second start, over the taskbar's notification area
    const auto trayCorner = [] {
        RECT r{};
        const HWND bar = FindWindowW(L"Shell_TrayWnd", nullptr);
        const HWND area = bar ? FindWindowExW(bar, nullptr, L"TrayNotifyWnd", nullptr) : nullptr;
        if (area) GetWindowRect(area, &r);
        else if (bar) { GetWindowRect(bar, &r); r.left = r.right - 1; }
        return POINT{(r.left + r.right) / 2, (r.top + r.bottom) / 2};
    };
    const auto open = [&](bool clicked) {
        model.refresh(false);
        if (!clicked || !GetCursorPos(&anchor)) anchor = trayCorner();
        place();
        panel->show();
        place();          // again once it is shown: moving to a monitor of another scale resizes it
        panel->raise();
        panel->requestActivate();
    };
    const auto toggle = [&] {
        if (panel->isVisible()) panel->hide();
        else if (QDateTime::currentMSecsSinceEpoch() - hiddenAt > 300) open(true);     // the click that just closed it
    };
    QObject::connect(&tray, &QSystemTrayIcon::activated, [&](QSystemTrayIcon::ActivationReason r) {
        if (r == QSystemTrayIcon::Trigger) toggle();
    });

    // a hidden window for the second start's message, and the mode's and accent's changes (the icon, the panel)
    WNDCLASSW c{};
    static std::function<void()> onOpen, onTheme;
    onOpen = [&] { open(false); };
    onTheme = [&] { look.refresh(); paint(); };
    c.lpfnWndProc = [](HWND h, UINT m, WPARAM w, LPARAM l) -> LRESULT {
        if (m == WM_APP + 1) onOpen();
        else if (m == WM_SETTINGCHANGE && l && lstrcmpW(reinterpret_cast<const wchar_t *>(l), L"ImmersiveColorSet") == 0) onTheme();
        return DefWindowProcW(h, m, w, l);
    };
    c.hInstance = GetModuleHandleW(nullptr);
    c.lpszClassName = kClass;
    RegisterClassW(&c);
    CreateWindowExW(0, kClass, L"", WS_OVERLAPPED, 0, 0, 0, 0, nullptr, nullptr, c.hInstance, nullptr);

    paint();
    tray.show();
    QTimer every;
    QObject::connect(&every, &QTimer::timeout, [&] { model.refresh(true); });
    every.start(5 * 60 * 1000);
    QTimer::singleShot(1500, [&] { model.refresh(true); });
    // the "resets in" of the tooltip moves on between answers
    QTimer tick;
    QObject::connect(&tick, &QTimer::timeout, [&] { tray.setToolTip(tooltip(model)); });
    tick.start(60 * 1000);

    const int rc = QApplication::exec();
    onOpen = nullptr;
    onTheme = nullptr;
    return rc;
}
