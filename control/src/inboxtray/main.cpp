// barch-inbox (Windows): what waits for a decision of yours in the music and video pipelines, as the bar's Inbox shows
// it on Linux (quickshell/inbox): the music review queue, the library albums the MusicBrainz sweep could not tie and
// the video dub jobs in review; and the Scimitar's battery, one thing to do while it is at 20 % or under (as
// barch-lightsd last read it, mousestate.h). A tray icon with the total, only while there is something
// (inbox-arrow-down in the taskbar's ink, the count on the accent); its tooltip lists each source, a click opens BArch
// Control on the first one, the menu on any (the battery is always there); a notification says what grew, and when the
// battery reaches 20 % and 10 %. The mouse has an icon of its own while it answers, in the color of its battery (levels.h,
// the bar's), with a bolt on its cable, and so has the UPS (upsicon.h). Asks every two minutes with the URLs and tokens of ~/.config/barch/music.json and
// video.json (read again each time); a NAS asleep only leaves the icon as it was.
//
//   barch-inbox          with one already running, asks again now
#include "inbox.h"
#include "levels.h"
#include "look.h"
#include "upsicon.h"

#include <QAction>
#include <QApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFontDatabase>
#include <QJsonDocument>
#include <QMenu>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPainter>
#include <QProcess>
#include <QSettings>
#include <QSystemTrayIcon>
#include <QTimer>

#include <functional>
#include <memory>

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

namespace {

constexpr const wchar_t *kClass = L"BArchInboxSignal";
constexpr const char *kRun = R"(HKEY_CURRENT_USER\Software\Microsoft\Windows\CurrentVersion\Run)";
constexpr const char *kRunName = "BArchInbox";

QJsonObject readJson(const QString &path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject{};
}

// inbox-arrow-down in the taskbar's ink, the total on the accent at its lower right
QIcon drawIcon(int total, const QColor &accent) {
    const bool dark = !SystemLook::lightTaskbar();
    const QColor ink(dark ? "#ffffff" : "#1b1b1b");
    const QString glyph = QString::fromUcs4(U"\U000F02FB");
    const QString number = total > 99 ? "99+" : QString::number(total);
    QIcon icon;
    for (int size : {16, 20, 24, 32, 40, 48, 64}) {
        QPixmap pm(size, size);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);
        QFont f("Symbols Nerd Font");
        f.setPixelSize(qRound(size * 0.92));
        p.setFont(f);
        p.setPen(ink);
        p.drawText(pm.rect(), Qt::AlignCenter, glyph);
        // the badge: as tall as 60 % of the icon, wider for more digits
        const qreal h = size * 0.6, w = std::max(h, h * (0.45 + 0.3 * number.size()));
        const QRectF badge(size - w, size - h, w, h);
        p.setPen(Qt::NoPen);
        p.setBrush(accent);
        p.drawRoundedRect(badge, h / 2, h / 2);
        QFont n("Segoe UI");
        n.setBold(true);
        n.setPixelSize(qRound(h * (number.size() > 2 ? 0.62 : 0.78)));
        p.setFont(n);
        p.setPen(accent.lightnessF() > 0.6 ? QColor("#000000") : QColor("#ffffff"));
        p.drawText(badge, Qt::AlignCenter, number);
        p.end();
        icon.addPixmap(pm);
    }
    return icon;
}

}  // namespace

int main(int argc, char *argv[]) {
    // one running: a second start only has it ask again
    const HANDLE mutex = CreateMutexW(nullptr, TRUE, L"Local\\BArchInbox");
    if (!mutex || GetLastError() == ERROR_ALREADY_EXISTS) {
        if (const HWND other = FindWindowW(kClass, nullptr)) PostMessageW(other, WM_APP + 1, 0, 0);
        return 0;
    }

    QApplication app(argc, argv);
    QApplication::setApplicationName("BArch Inbox");
    QApplication::setQuitOnLastWindowClosed(false);
    QFontDatabase::addApplicationFont(":/fonts/SymbolsNerdFont-Regular.ttf");

    SystemLook look;
    QNetworkAccessManager net;
    QSystemTrayIcon tray;
    QMenu menu;
    QList<inbox::Source> shown = inbox::sources();
    QList<inbox::Source> last;          // the last answer, for what grew (empty before the first)
    bool anyAnswer = false;
    mousestate::State mouse;
    int mouseWarned = 0;          // the battery warning given this discharge (mousestate::warn)
    QString messagePage;          // what the last notification is about

    // BArch Control, next to this program, on a page
    const auto openPage = [](const QString &page) {
        QProcess::startDetached(QApplication::applicationDirPath() + "/barch-control.exe", {"--page", page});
    };

    QList<QAction *> lines;
    for (const inbox::Source &s : shown) {
        QAction *a = menu.addAction(s.label);
        const QString page = s.page;
        QObject::connect(a, &QAction::triggered, [=] { openPage(page); });
        lines << a;
    }
    menu.addSeparator();
    QAction *refresh = menu.addAction("Refresh");
    QAction *startup = menu.addAction("Start with Windows");
    startup->setCheckable(true);
    menu.addSeparator();
    QAction *quit = menu.addAction("Quit");
    tray.setContextMenu(&menu);

    QSettings run(kRun, QSettings::NativeFormat);
    const QString self = '"' + QDir::toNativeSeparators(QApplication::applicationFilePath()) + '"';
    QSettings state(QSettings::UserScope, "BArch", "Inbox");
    if (!state.value("seen").toBool()) {          // the first run registers it at logon, as barch-claude does
        run.setValue(kRunName, self);
        state.setValue("seen", true);
    }
    startup->setChecked(run.contains(kRunName));
    QObject::connect(startup, &QAction::toggled, [&](bool on) { on ? run.setValue(kRunName, self) : run.remove(kRunName); });
    QObject::connect(quit, &QAction::triggered, &app, &QApplication::quit);

    const auto paint = [&] {
        const int total = inbox::total(shown);
        for (int i = 0; i < shown.size(); ++i) {
            const inbox::Source &s = shown[i];
            if (s.local) lines[i]->setText(s.label + "  " + s.detail);
            else lines[i]->setText(s.ok ? QString("%1  %2").arg(s.label).arg(s.count) : s.label + "  (no answer)");
        }
        tray.setIcon(drawIcon(total, look.accent()));
        tray.setToolTip(inbox::tooltip(shown, anyAnswer));
        tray.setVisible(total > 0);          // as the bar's: only while there is something
    };

    // the mouse, as the bar's widget: while it answers, or sleeps with the last level it said (faded)
    QSystemTrayIcon mouseTray;
    mouseTray.setContextMenu(&menu);
    int mouseLevel = -1;
    QString mouseDrawn;
    const auto paintMouse = [&] {
        const mousestate::State s = mousestate::read();
        const qint64 now = QDateTime::currentSecsSinceEpoch();
        const bool cable = s.link == "cable", asleep = s.link == "asleep";
        if (s.link == "receiver" && s.battery >= 0) mouseLevel = s.battery;
        const bool on = mousestate::fresh(s, now) && (cable || (mouseLevel >= 0 && (asleep || s.link == "receiver")));
        if (on) {
            const levels::Tones t = levels::read(!SystemLook::lightTaskbar());
            QColor ink = cable ? t.green : levels::color(mouseLevel, t);
            if (asleep) ink.setAlphaF(0.45);
            const QString drawn = ink.name(QColor::HexArgb) + (cable ? "+" : "");
            if (drawn != mouseDrawn) mouseTray.setIcon(levels::icon(U'\U000F037D', ink, cable));
            mouseDrawn = drawn;
            const QString last = (cable || asleep) && mouseLevel >= 0 ? QString(" (last %1%)").arg(mouseLevel) : QString();
            mouseTray.setToolTip("Scimitar: " + mousestate::describe(s, now) + last);
        }
        if (mouseTray.isVisible() != on) mouseTray.setVisible(on);
    };
    QObject::connect(&mouseTray, &QSystemTrayIcon::activated, [&](QSystemTrayIcon::ActivationReason r) {
        if (r == QSystemTrayIcon::Trigger) openPage("machine/keys");
    });

    // the UPS: on a machine that has one; what it says changes every few seconds, the icon only when it looks different
    QSystemTrayIcon upsTray;
    upsTray.setContextMenu(&menu);
    QString upsDrawn;
    const auto paintUps = [&] {
        const QJsonObject s = upsicon::read();
        const double now = QDateTime::currentMSecsSinceEpoch() / 1000.0;
        const bool on = s["known"].toBool();
        if (on) {
            const levels::Tones t = levels::read(!SystemLook::lightTaskbar());
            const QString drawn = QString("%1 %2 %3 %4 %5").arg(upsicon::ink(s, now, t).name()).arg(upsicon::answers(s, now))
                                      .arg(s["on_battery"].toBool()).arg(s["charging"].toBool()).arg(s["replace"].toBool());
            if (drawn != upsDrawn) upsTray.setIcon(upsicon::icon(s, now, t));
            upsDrawn = drawn;
            upsTray.setToolTip(upsicon::tooltip(s, now));
        }
        if (upsTray.isVisible() != on) upsTray.setVisible(on);
    };
    QObject::connect(&upsTray, &QSystemTrayIcon::activated, [&](QSystemTrayIcon::ActivationReason r) {
        if (r == QSystemTrayIcon::Trigger) openPage("house/ups");
    });

    // one round: the three answers, then the icon; a source that does not answer keeps its last count
    int pending = 0;
    QList<inbox::Source> round;
    const auto finish = [&] {
        anyAnswer = std::any_of(round.begin(), round.end(), [](const inbox::Source &s) { return s.ok && !s.local; });
        for (int i = 0; i < round.size(); ++i)
            if (!round[i].ok && !round[i].local) round[i].count = shown[i].count;          // its last count, still shown
        const QStringList news = inbox::grown(last, round);
        shown = round;
        last = round;
        paint();
        int say = 0;
        mouseWarned = mousestate::warn(mouseWarned, mouse, QDateTime::currentSecsSinceEpoch(), &say);
        if (say && tray.isVisible()) {
            messagePage = "machine/keys";
            tray.showMessage("Scimitar", mousestate::warning(mouse), QSystemTrayIcon::Warning, 15000);
        } else if (!news.isEmpty() && tray.isVisible()) {
            messagePage = inbox::firstPage(shown);
            tray.showMessage("Waiting for you", news.join("\n"), QSystemTrayIcon::Information, 10000);
        }
    };
    const auto ask = [&](int index, const QString &url, const QString &token, const QString &path,
                         int (*count)(const QJsonObject &, bool *)) {
        if (url.isEmpty() || token.isEmpty()) return;          // not configured: never answers
        ++pending;
        QNetworkRequest req(QUrl(url + path));
        req.setRawHeader("X-Barch-Token", token.toUtf8());
        req.setTransferTimeout(20000);
        QNetworkReply *r = net.get(req);
        QObject::connect(r, &QNetworkReply::finished, [&, r, index, count] {
            r->deleteLater();
            if (r->error() == QNetworkReply::NoError) {
                bool ok = false;
                const int n = count(QJsonDocument::fromJson(r->readAll()).object(), &ok);
                round[index].ok = ok;
                round[index].count = n;
            }
            if (--pending == 0) finish();
        });
    };
    std::function<void()> refreshNow = [&] {
        if (pending > 0) return;
        round = inbox::sources();
        mouse = mousestate::read();
        inbox::fillMouse(round[3], mouse, QDateTime::currentSecsSinceEpoch());
        const QString home = QDir::homePath();
        const QJsonObject music = readJson(home + "/.config/barch/music.json");
        const QJsonObject video = readJson(home + "/.config/barch/video.json").value("pipeline").toObject();
        const auto strip = [](QString u) { while (u.endsWith('/')) u.chop(1); return u; };
        const QString mu = strip(music.value("url").toString()), mt = music.value("token").toString();
        const QString vu = strip(video.value("url").toString()), vt = video.value("token").toString();
        ask(0, mu, mt, "/api/status", inbox::reviewCount);
        ask(1, mu, mt, "/api/library/sweep", inbox::decideCount);
        ask(2, vu, vt, "/api/status", inbox::reviewCount);
        if (pending == 0) finish();          // nothing configured
    };
    QObject::connect(refresh, &QAction::triggered, [&] { refreshNow(); });
    QObject::connect(&tray, &QSystemTrayIcon::activated, [&](QSystemTrayIcon::ActivationReason r) {
        if (r == QSystemTrayIcon::Trigger) openPage(inbox::firstPage(shown));
    });
    QObject::connect(&tray, &QSystemTrayIcon::messageClicked, [&] { openPage(messagePage.isEmpty() ? inbox::firstPage(shown) : messagePage); });

    // a hidden window for the second start's message, and the mode's and accent's changes (the icon)
    WNDCLASSW c{};
    static std::function<void()> onAsk, onTheme;
    onAsk = [&] { refreshNow(); };
    onTheme = [&] { look.refresh(); paint(); };
    c.lpfnWndProc = [](HWND h, UINT m, WPARAM w, LPARAM l) -> LRESULT {
        if (m == WM_APP + 1) onAsk();
        else if (m == WM_SETTINGCHANGE && l && lstrcmpW(reinterpret_cast<const wchar_t *>(l), L"ImmersiveColorSet") == 0) onTheme();
        return DefWindowProcW(h, m, w, l);
    };
    c.hInstance = GetModuleHandleW(nullptr);
    c.lpszClassName = kClass;
    RegisterClassW(&c);
    CreateWindowExW(0, kClass, L"", WS_OVERLAPPED, 0, 0, 0, 0, nullptr, nullptr, c.hInstance, nullptr);

    paint();
    paintMouse();
    paintUps();
    QTimer mouseEvery;          // a small file: the cable, the level and the palette show within seconds
    QObject::connect(&mouseEvery, &QTimer::timeout, [&] { paintMouse(); paintUps(); });
    mouseEvery.start(3000);
    QTimer every;
    QObject::connect(&every, &QTimer::timeout, [&] { refreshNow(); });
    every.start(2 * 60 * 1000);
    QTimer::singleShot(1500, [&] { refreshNow(); });

    const int rc = QApplication::exec();
    onAsk = nullptr;
    onTheme = nullptr;
    return rc;
}
