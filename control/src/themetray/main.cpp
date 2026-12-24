// barch-theme (Windows): Light / Dark / Auto in the tray, the Control Center's choice (Theme.qml) for the Windows
// theme. Auto is light from 8 to 18; a change made elsewhere meanwhile stays until the next turn of the hours.
// The choice is saved in ~/.local/state/quickshell/appearance, as on Linux.
// At logon it also looks for a newer BArch on GitHub and brings it, and at the logoff it sends what is only here
// (update.h, scripts/autosync.sh; barch-events and barch-autosync.service do on Linux).
// It also keeps the other apps' tray icons on the taskbar, and in their place after an update (traykeep.h).
//
// It also paints Windows with the palette of the mode (the accent, Windows Terminal's schemes, the wallpaper
// and the lock screen: winlook.h)
// and points the cursor at Bibata Classic or Ice.
//
//   barch-theme [light|dark|auto]      with one already running, tells it the choice
//   barch-theme apply                  with one already running, has it read the palette and wallpaper choice again
#include "palette.h"
#include "schedule.h"
#include "traykeep.h"
#include "update.h"
#include "winlook.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <knownfolders.h>
#include <objidl.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <wtsapi32.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <thread>

#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Storage.h>
#include <winrt/Windows.System.UserProfile.h>

namespace Gdiplus { using std::max; using std::min; }
#include <gdiplus.h>

namespace {

enum Choice : UINT { None = 0, Light = 1, Dark = 2, Auto = 3 };
constexpr UINT kStartup = 10, kQuit = 11, kUpdate = 12;
constexpr UINT kTray = WM_APP + 1, kChoose = WM_APP + 2, kChecked = WM_APP + 3, kApply = WM_APP + 4, kRendered = WM_APP + 5;
constexpr UINT_PTR kTimer = 1;
constexpr DWORD kSaveMs = 60000;          // the longest a logoff is held
constexpr const wchar_t *kClass = L"BArchTheme";
constexpr const wchar_t *kPersonalize = LR"(Software\Microsoft\Windows\CurrentVersion\Themes\Personalize)";
constexpr const wchar_t *kRun = LR"(Software\Microsoft\Windows\CurrentVersion\Run)";
constexpr const char *kNames[] = {"", "light", "dark", "auto"};

HWND window;
UINT taskbarCreated;
Choice choice = Auto;
int lastAuto = -1;          // the mode the hours last asked for
HICON icon;
update::Status barch;       // as last checked
bool checking = false;      // a check or an update is running

// ---------------------------------------------------------------- settings

std::filesystem::path statePath() {
    wchar_t home[MAX_PATH]{};
    GetEnvironmentVariableW(L"USERPROFILE", home, MAX_PATH);
    return std::filesystem::path(home) / ".local" / "state" / "quickshell" / "appearance";
}

Choice parse(const std::string &s) {
    for (UINT i = Light; i <= Auto; ++i)
        if (s == kNames[i]) return static_cast<Choice>(i);
    return None;
}

Choice load() {
    std::ifstream f(statePath());
    std::string s;
    f >> s;
    return parse(s);
}

void save() {
    std::error_code e;
    std::filesystem::create_directories(statePath().parent_path(), e);
    std::ofstream(statePath(), std::ios::trunc) << kNames[choice] << '\n';
}

bool startsWithWindows() {
    return RegGetValueW(HKEY_CURRENT_USER, kRun, kClass, RRF_RT_REG_SZ, nullptr, nullptr, nullptr) == ERROR_SUCCESS;
}

void setStartup(bool on) {
    if (!on) {
        RegDeleteKeyValueW(HKEY_CURRENT_USER, kRun, kClass);
        return;
    }
    wchar_t exe[MAX_PATH]{};
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    const std::wstring v = L"\"" + std::wstring(exe) + L"\"";
    RegSetKeyValueW(HKEY_CURRENT_USER, kRun, kClass, REG_SZ, v.c_str(), static_cast<DWORD>((v.size() + 1) * sizeof(wchar_t)));
}

// ---------------------------------------------------------------- the Windows theme

bool lightValue(const wchar_t *name) {
    DWORD v = 1, n = sizeof v;
    RegGetValueW(HKEY_CURRENT_USER, kPersonalize, name, RRF_RT_REG_DWORD, nullptr, &v, &n);
    return v != 0;
}

void setLight(bool light) {
    if (lightValue(L"AppsUseLightTheme") == light && lightValue(L"SystemUsesLightTheme") == light) return;
    const DWORD v = light;
    for (const wchar_t *name : {L"SystemUsesLightTheme", L"AppsUseLightTheme"})
        RegSetKeyValueW(HKEY_CURRENT_USER, kPersonalize, name, REG_DWORD, &v, sizeof v);
    SendMessageTimeoutW(HWND_BROADCAST, WM_SETTINGCHANGE, 0, reinterpret_cast<LPARAM>(L"ImmersiveColorSet"),
                        SMTO_ABORTIFHUNG, 200, nullptr);
}

std::string readAll(const std::filesystem::path &p) {
    std::ifstream f(p, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(f), {});
}

// the BArch apps' theme.json (palette.h) for the mode the apps are in now, whoever changed it; rewritten only when
// it differs, and whole (a reader never sees half of it)
void writeTheme() {
    const auto palettes = update::script().parent_path().parent_path() / "quickshell" / ".config" / "quickshell" / "theme" / "palettes.json";
    const std::string p = readAll(palettes);
    if (p.empty()) return;
    const auto dir = statePath().parent_path();
    const std::string json = palette::themeJson(p, readAll(dir / "flavors.json"), !lightValue(L"AppsUseLightTheme"));
    if (json == readAll(dir / "theme.json")) return;
    std::error_code e;
    std::filesystem::create_directories(dir, e);
    const auto tmp = dir / "theme.json.tmp";
    std::ofstream(tmp, std::ios::binary | std::ios::trunc) << json;
    MoveFileExW(tmp.c_str(), (dir / "theme.json").c_str(), MOVEFILE_REPLACE_EXISTING);
}

// the pointer in the apps' mode: Bibata Classic (black, white edge) when light, Ice (white, black edge) when dark, the
// files in <repo>/control/cursors; written only when the arrow is not that set's already
void writeCursors() {
    const auto repo = update::script().parent_path().parent_path();
    if (repo.empty()) return;
    const bool light = lightValue(L"AppsUseLightTheme");
    const auto dir = repo / "control" / "cursors" / (light ? "classic" : "ice");
    std::error_code e;
    if (!std::filesystem::exists(dir / "Pointer.cur", e)) return;
    static const struct { const wchar_t *role, *file; } kRoles[] = {
        {L"Arrow", L"Pointer.cur"},   {L"Help", L"Help.cur"},         {L"AppStarting", L"Work.ani"},
        {L"Wait", L"Busy.ani"},       {L"Crosshair", L"Cross.cur"},   {L"IBeam", L"Text.cur"},
        {L"NWPen", L"Handwriting.cur"}, {L"No", L"Unavailable.cur"},  {L"SizeNS", L"Vert.cur"},
        {L"SizeWE", L"Horz.cur"},     {L"SizeNWSE", L"Dgn1.cur"},     {L"SizeNESW", L"Dgn2.cur"},
        {L"SizeAll", L"Move.cur"},    {L"UpArrow", L"Alternate.cur"}, {L"Hand", L"Link.cur"},
        {L"Pin", L"Pin.cur"},         {L"Person", L"Person.cur"},
    };
    const wchar_t *key = L"Control Panel\\Cursors";
    auto set = [&](const wchar_t *name, const std::wstring &v) {
        RegSetKeyValueW(HKEY_CURRENT_USER, key, name, REG_SZ, v.c_str(), DWORD((v.size() + 1) * sizeof(wchar_t)));
    };
    wchar_t now[MAX_PATH]{};
    DWORD n = sizeof now;
    RegGetValueW(HKEY_CURRENT_USER, key, L"Arrow", RRF_RT_REG_SZ, nullptr, now, &n);
    if ((dir / "Pointer.cur").wstring() == now) return;
    for (const auto &r : kRoles) set(r.role, (dir / r.file).wstring());
    set(nullptr, light ? L"Bibata Modern Classic" : L"Bibata Modern Ice");
    SystemParametersInfoW(SPI_SETCURSORS, 0, nullptr, SPIF_SENDCHANGE);
}

// ---------------------------------------------------------------- the palette on Windows (winlook.h)

std::filesystem::path knownFolder(REFKNOWNFOLDERID id) {
    PWSTR p = nullptr;
    std::filesystem::path out;
    if (SUCCEEDED(SHGetKnownFolderPath(id, 0, nullptr, &p))) out = p;
    CoTaskMemFree(p);
    return out;
}

// the accent of the mode's palette, as Settings' "Accent color" writes it (automatic accent off), every app's accent
// following the broadcast; in Dark mode the taskbar and Start take the palette's background (winlook::windowsShades).
// Nothing is written when it is that color already.
void writeAccent(const std::string &palettes, const std::string &flavors, bool dark) {
    const auto p = palette::member(palettes, palette::flavor(palettes, flavors, dark));
    const auto it = p.find("accent");
    if (it == p.end()) return;
    const winlook::Rgb accent = winlook::parse(it->second);
    const auto crust = p.find("crust");
    const auto shades = winlook::windowsShades(accent, winlook::parse(crust == p.end() ? "#000000" : crust->second), dark);
    DWORD bytes[8];
    for (int i = 0; i < 8; ++i) bytes[i] = winlook::abgr(shades[i]);
    // the taskbar and Start in those shades: Windows allows it only with the system in Dark mode
    const DWORD prevalence = dark ? 1 : 0;
    DWORD was = 2, wn = sizeof was;
    RegGetValueW(HKEY_CURRENT_USER, kPersonalize, L"ColorPrevalence", RRF_RT_REG_DWORD, nullptr, &was, &wn);
    const bool prevalenceChanged = was != prevalence;
    if (prevalenceChanged) RegSetKeyValueW(HKEY_CURRENT_USER, kPersonalize, L"ColorPrevalence", REG_DWORD, &prevalence, sizeof prevalence);
    const wchar_t *kAccent = LR"(Software\Microsoft\Windows\CurrentVersion\Explorer\Accent)";
    DWORD now[8]{}, n = sizeof now;
    if (RegGetValueW(HKEY_CURRENT_USER, kAccent, L"AccentPalette", RRF_RT_REG_BINARY, nullptr, now, &n) == ERROR_SUCCESS &&
        n == sizeof now && std::equal(now, now + 8, bytes)) {
        if (prevalenceChanged)
            SendMessageTimeoutW(HWND_BROADCAST, WM_SETTINGCHANGE, 0, reinterpret_cast<LPARAM>(L"ImmersiveColorSet"),
                                SMTO_ABORTIFHUNG, 200, nullptr);
        return;
    }
    auto dword = [](const wchar_t *key, const wchar_t *name, DWORD v) {
        RegSetKeyValueW(HKEY_CURRENT_USER, key, name, REG_DWORD, &v, sizeof v);
    };
    RegSetKeyValueW(HKEY_CURRENT_USER, kAccent, L"AccentPalette", REG_BINARY, bytes, sizeof bytes);
    dword(kAccent, L"AccentColorMenu", winlook::abgr(shades[4]));
    dword(kAccent, L"StartColorMenu", winlook::abgr(shades[5]));
    const wchar_t *kDwm = LR"(Software\Microsoft\Windows\DWM)";
    dword(kDwm, L"AccentColor", winlook::abgr(accent));
    dword(kDwm, L"ColorizationColor", winlook::argb(accent));
    dword(kDwm, L"ColorizationAfterglow", winlook::argb(accent));
    dword(LR"(Control Panel\Desktop)", L"AutoColorization", 0);
    SendMessageTimeoutW(HWND_BROADCAST, WM_SETTINGCHANGE, 0, reinterpret_cast<LPARAM>(L"ImmersiveColorSet"),
                        SMTO_ABORTIFHUNG, 200, nullptr);
}

// Windows Terminal's "BArch Dark" and "BArch Light" schemes, in a fragment of its own (read when it starts)
void writeTerminal(const std::string &palettes, const std::string &flavors) {
    const auto local = knownFolder(FOLDERID_LocalAppData);
    if (local.empty()) return;
    const auto dir = local / "Microsoft" / "Windows Terminal" / "Fragments" / "BArch";
    const std::string json = winlook::fragment(palettes, flavors);
    if (json == readAll(dir / "barch.json")) return;
    std::error_code e;
    std::filesystem::create_directories(dir, e);
    std::ofstream(dir / "barch.json", std::ios::binary | std::ios::trunc) << json;
}

// the wallpaper: the scene chosen (wallpaper.json's "desktop", the file the bar keeps on Linux) in the colors of the
// mode's palette, from ~/Pictures/Wallpapers as tools/make_wallpapers.py draws it; primary.png on a landscape monitor,
// secondary.png on a portrait one. A palette not drawn yet is drawn in the background first (a minute or so).
HANDLE renderer = nullptr, rendererWait = nullptr;
std::set<std::string> renderFailed;     // drawn once and still missing: not tried again until the next start

void render(const std::string &name) {
    if (renderer || renderFailed.count(name)) return;
    const auto repo = update::script().parent_path().parent_path();
    wchar_t python[MAX_PATH]{};
    if (repo.empty() || !SearchPathW(nullptr, L"python.exe", nullptr, MAX_PATH, python, nullptr)) return;
    const auto out = knownFolder(FOLDERID_Profile) / "Pictures" / "Wallpapers";
    std::wstring cmd = L"\"" + std::wstring(python) + L"\" \"" + (repo / "tools" / "make_wallpapers.py").wstring() + L"\" \"" +
                       out.wstring() + L"\" -p " + std::filesystem::path(name).wstring();
    STARTUPINFOW si{sizeof si};
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW | BELOW_NORMAL_PRIORITY_CLASS,
                        nullptr, nullptr, &si, &pi))
        return;
    CloseHandle(pi.hThread);
    renderer = pi.hProcess;
    renderFailed.insert(name);          // cleared below if the files are there afterwards
    RegisterWaitForSingleObject(&rendererWait, renderer,
                                [](PVOID, BOOLEAN) { PostMessageW(window, kRendered, 0, 0); }, nullptr, INFINITE,
                                WT_EXECUTEONLYONCE);
}

// the lock screen: wallpaper.json's "lock" scene (the desktop's when it has none, as on Linux) in the same palette,
// the full primary.png (Windows blurs it itself behind the sign-in; the small *-lock.png are the Linux lock's).
// WinRT's LockScreen, on a thread of its own (its calls block), and only when the file changed.
std::wstring lockSet;               // the file last given to the lock screen

void writeLock(const std::filesystem::path &file) {
    if (file.wstring() == lockSet) return;
    lockSet = file.wstring();
    std::thread([path = lockSet, uri = L"file:///" + file.generic_wstring()] {
        try {
            winrt::init_apartment();
            using namespace winrt::Windows;
            const auto now = System::UserProfile::LockScreen::OriginalImageFile();
            if (now && now.AbsoluteUri() == Foundation::Uri(uri).AbsoluteUri()) return;
            const auto f = Storage::StorageFile::GetFileFromPathAsync(path).get();
            System::UserProfile::LockScreen::SetImageFileAsync(f).get();
        } catch (...) {}            // a policy that owns the lock screen, a file gone: the desktop is still painted
    }).detach();
}

std::string sceneOf(const std::string &json, const char *key, const std::string &fallback) {
    const std::string s = palette::value(json, key);
    return s.empty() || s.find_first_of("/\\.") != std::string::npos ? fallback : s;
}

void writeWallpaper(const std::string &palettes, const std::string &flavors, bool dark) {
    const std::string name = palette::flavor(palettes, flavors, dark);
    const std::string picked = readAll(statePath().parent_path() / "wallpaper.json");
    const std::string scene = sceneOf(picked, "desktop", "mountains");
    const auto dir = knownFolder(FOLDERID_Profile) / "Pictures" / "Wallpapers" / name / scene;
    std::error_code e;
    if (!std::filesystem::exists(dir / "primary.png", e)) return render(name);
    renderFailed.erase(name);
    const auto lock = dir.parent_path() / sceneOf(picked, "lock", scene) / "primary.png";
    if (std::filesystem::exists(lock, e)) writeLock(lock);
    IDesktopWallpaper *w = nullptr;
    if (FAILED(CoCreateInstance(CLSID_DesktopWallpaper, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&w)))) return;
    UINT count = 0;
    w->GetMonitorDevicePathCount(&count);
    for (UINT i = 0; i < count; ++i) {
        PWSTR id = nullptr;
        if (FAILED(w->GetMonitorDevicePathAt(i, &id))) continue;
        RECT r{};
        if (SUCCEEDED(w->GetMonitorRECT(id, &r))) {          // fails for a monitor that is not on
            const bool portrait = r.bottom - r.top > r.right - r.left;
            auto file = dir / (portrait ? "secondary.png" : "primary.png");
            if (!std::filesystem::exists(file, e)) file = dir / "primary.png";
            PWSTR now = nullptr;
            const bool same = SUCCEEDED(w->GetWallpaper(id, &now)) && now && file.wstring() == now;
            CoTaskMemFree(now);
            if (!same) w->SetWallpaper(id, file.c_str());
        }
        CoTaskMemFree(id);
    }
    DESKTOP_WALLPAPER_POSITION pos{};
    if (SUCCEEDED(w->GetPosition(&pos)) && pos != DWPOS_FILL) w->SetPosition(DWPOS_FILL);
    w->Release();
}

// everything the palette paints on Windows, for the mode the apps are in now; each part writes only what changed
void applyLook() {
    static bool busy = false;           // writeAccent's broadcast comes back here
    if (busy) return;
    busy = true;
    const auto repo = update::script().parent_path().parent_path();
    const std::string palettes = repo.empty() ? std::string() :
        readAll(repo / "quickshell" / ".config" / "quickshell" / "theme" / "palettes.json");
    if (!palettes.empty()) {
        const std::string flavors = readAll(statePath().parent_path() / "flavors.json");
        const bool dark = !lightValue(L"AppsUseLightTheme");
        writeAccent(palettes, flavors, dark);
        writeTerminal(palettes, flavors);
        writeWallpaper(palettes, flavors, dark);
        // the other side's palette drawn ahead, so the turn of the mode finds its wallpapers ready
        const std::string other = palette::flavor(palettes, flavors, !dark);
        std::error_code e;
        if (!std::filesystem::exists(knownFolder(FOLDERID_Profile) / "Pictures" / "Wallpapers" / other / "scenes.json", e))
            render(other);
    }
    busy = false;
}

void refreshAll() {
    writeTheme();
    writeCursors();
    applyLook();
}

// sets the timer for the next turn too: nothing runs until then
void applyAuto(bool force) {
    KillTimer(window, kTimer);
    if (choice != Auto) return;
    SYSTEMTIME t;
    GetLocalTime(&t);
    const int mode = schedule::light(t.wHour);
    if (force || mode != lastAuto) {
        lastAuto = mode;
        setLight(mode != 0);
    }
    SetTimer(window, kTimer, schedule::untilChange(t.wHour, t.wMinute, t.wSecond) + 500, nullptr);
}

// ---------------------------------------------------------------- tray

HICON draw() {
    using namespace Gdiplus;
    const int size = std::max(16, GetSystemMetricsForDpi(SM_CXSMICON, GetDpiForSystem()));
    Bitmap bmp(size, size, PixelFormat32bppARGB);
    {
        Graphics g(&bmp);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.ScaleTransform(size / 16.0f, size / 16.0f);
        const Color c = lightValue(L"SystemUsesLightTheme") ? Color(255, 30, 30, 30) : Color(255, 255, 255, 255);
        SolidBrush brush(c);
        Pen pen(c, 1.5f);
        if (choice == Light) {          // sun
            g.FillEllipse(&brush, 4.8f, 4.8f, 6.4f, 6.4f);
            for (int i = 0; i < 8; ++i) {
                const float a = i * 3.14159265f / 4, x = std::cos(a), y = std::sin(a);
                g.DrawLine(&pen, 8 + x * 5.0f, 8 + y * 5.0f, 8 + x * 7.2f, 8 + y * 7.2f);
            }
        } else if (choice == Dark) {    // moon
            GraphicsPath whole, bite;
            whole.AddEllipse(1.5f, 1.5f, 13.0f, 13.0f);
            bite.AddEllipse(6.2f, -0.8f, 11.0f, 11.0f);
            g.SetClip(&bite, CombineModeExclude);
            g.FillPath(&brush, &whole);
        } else {                        // half day, half night
            g.DrawEllipse(&pen, 1.75f, 1.75f, 12.5f, 12.5f);
            g.FillPie(&brush, 1.75f, 1.75f, 12.5f, 12.5f, 90, 180);
        }
    }
    HICON h = nullptr;
    bmp.GetHICON(&h);
    return h;
}

void tray(DWORD message) {
    const HICON old = icon;
    icon = draw();
    NOTIFYICONDATAW n{};
    n.cbSize = sizeof n;
    n.hWnd = window;
    n.uID = 1;
    n.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP | NIF_SHOWTIP;
    n.uCallbackMessage = kTray;
    n.hIcon = icon;
    wsprintfW(n.szTip, choice == Light ? L"Theme: Light" : choice == Dark ? L"Theme: Dark" : L"Theme: Auto (%s now)",
              lightValue(L"AppsUseLightTheme") ? L"light" : L"dark");
    // at logon the taskbar may not be there yet: TaskbarCreated adds it then
    Shell_NotifyIconW(message, &n);
    if (message == NIM_ADD) {
        n.uVersion = NOTIFYICON_VERSION_4;
        Shell_NotifyIconW(NIM_SETVERSION, &n);
    }
    if (old) DestroyIcon(old);
}

void choose(Choice c) {
    choice = c;
    save();
    if (c == Auto) applyAuto(true);
    else {
        KillTimer(window, kTimer);
        setLight(c == Light);
    }
    tray(NIM_MODIFY);
}

// ---------------------------------------------------------------- BArch's own updates

enum class Ask : WPARAM { Startup, Menu, Updated };

std::wstring wide(const std::string &s) {
    std::wstring w(MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0), 0);
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), static_cast<int>(w.size()));
    return w;
}

void balloon(const wchar_t *title, const std::wstring &body) {
    NOTIFYICONDATAW n{};
    n.cbSize = sizeof n;
    n.hWnd = window;
    n.uID = 1;
    n.uFlags = NIF_INFO;
    n.dwInfoFlags = NIIF_INFO;
    lstrcpynW(n.szInfoTitle, title, ARRAYSIZE(n.szInfoTitle));
    lstrcpynW(n.szInfo, body.c_str(), ARRAYSIZE(n.szInfo));
    Shell_NotifyIconW(NIM_MODIFY, &n);
}

// off the window's thread; the answer comes back as kChecked
void look(Ask ask) {
    if (checking) return;
    checking = true;
    std::thread([ask] {
        auto s = std::make_unique<update::Status>();
        if (ask == Ask::Updated) update::apply();
        for (int i = 0; i < (ask == Ask::Startup ? 30 : 1) && !s->ok; ++i) {
            if (ask == Ask::Startup) Sleep(30000);          // the network and the taskbar come up first
            *s = update::check();
        }
        if (PostMessageW(window, kChecked, static_cast<WPARAM>(ask), reinterpret_cast<LPARAM>(s.get()))) s.release();
    }).detach();
}

void checked(Ask ask, const update::Status &s) {
    checking = false;
    if (s.ok) barch = s;
    if (!s.ok) {
        if (ask == Ask::Menu) balloon(L"BArch", L"GitHub did not answer.");
    } else if (ask == Ask::Updated) {          // its console said how it went
    } else if (ask == Ask::Startup && s.automatic()) {
        // it says itself how it went: the build may replace this program meanwhile
        if (const HANDLE p = update::autosync(L"login")) CloseHandle(p);
    } else if (s.available()) {
        balloon(L"BArch update", wide(s.text) + (s.local.empty() ? L"" : L"\nOnly here: " + wide(s.local)) + L"\nClick to update.");
    } else if (!s.local.empty()) {
        balloon(L"BArch: not on both systems yet", L"Only here: " + wide(s.local));
    } else if (ask == Ask::Menu) {
        balloon(L"BArch", L"This is the newest version.");
    }
}

// ---------------------------------------------------------------- the other apps' tray icons

namespace keep {

constexpr const wchar_t *kIcons = LR"(Control Panel\NotifyIconSettings)";
constexpr DWORD kSettle = 1500;             // Explorer writes a new icon's key in more than one go
constexpr ULONGLONG kHold = 120000;         // what was decided for a new icon is held this long against Explorer

struct Held {
    bool hasPromoted = false, promoted = false;
    bool hasAfter = false;
    uint64_t after = 0;                     // the id it stands right after (0: the first)
    ULONGLONG until = 0;
};

std::filesystem::path stateDir() {
    wchar_t home[MAX_PATH]{};
    GetEnvironmentVariableW(L"USERPROFILE", home, MAX_PATH);
    return std::filesystem::path(home) / ".local" / "state" / "barch";
}

void note(const std::wstring &what) {
    std::error_code e;
    std::filesystem::create_directories(stateDir(), e);
    SYSTEMTIME t;
    GetLocalTime(&t);
    char stamp[32];
    wsprintfA(stamp, "%04d-%02d-%02d %02d:%02d:%02d ", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    const std::wstring w = what + L"\n";
    std::string s(WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr), 0);
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), s.data(), static_cast<int>(s.size()), nullptr, nullptr);
    std::ofstream(stateDir() / "tray.log", std::ios::app) << stamp << s;
}

// the ids seen before; none yet means the first run, which only takes note of them
bool loadKnown(std::set<uint64_t> &known) {
    std::ifstream f(stateDir() / "tray-known");
    if (!f) return false;
    for (uint64_t id; f >> id;) known.insert(id);
    return true;
}

void saveKnown(const std::set<uint64_t> &known) {
    std::error_code e;
    std::filesystem::create_directories(stateDir(), e);
    std::ofstream f(stateDir() / "tray-known", std::ios::trunc);
    for (uint64_t id : known) f << id << '\n';
}

std::string utf8(const std::wstring &w) {
    std::string s(WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr), 0);
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), s.data(), static_cast<int>(s.size()), nullptr, nullptr);
    return s;
}

std::wstring wide(const std::string &s) {
    std::wstring w(MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0), 0);
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), static_cast<int>(w.size()));
    return w;
}

// each app across its versions, left to right, a line each: 1 (shown) or 0, a tab, its traykeep::identity()
std::vector<traykeep::App> loadApps() {
    std::vector<traykeep::App> apps;
    std::ifstream f(stateDir() / "tray-apps", std::ios::binary);
    for (std::string line; std::getline(f, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.size() < 3 || line[1] != '\t') continue;
        apps.push_back({wide(line.substr(2)), line[0] == '1'});
    }
    return apps;
}

void saveApps(const std::vector<traykeep::App> &apps) {
    std::error_code e;
    std::filesystem::create_directories(stateDir(), e);
    std::ofstream f(stateDir() / "tray-apps", std::ios::binary | std::ios::trunc);
    for (const auto &a : apps) f << (a.promoted ? '1' : '0') << '\t' << utf8(a.identity) << '\n';
}

// "{known folder GUID}\rest" as Explorer stores it, made a real path; empty when it cannot be
std::wstring realPath(const std::wstring &stored) {
    if (stored.empty() || stored[0] != L'{') return stored;
    const size_t close = stored.find(L'}');
    if (close == std::wstring::npos) return {};
    GUID id;
    if (FAILED(CLSIDFromString(stored.substr(0, close + 1).c_str(), &id))) return {};
    PWSTR base = nullptr;
    std::wstring out;
    if (SUCCEEDED(SHGetKnownFolderPath(id, 0, nullptr, &base))) out = std::wstring(base) + stored.substr(close + 1);
    CoTaskMemFree(base);
    return out;
}

std::wstring name(const std::wstring &path) { return std::filesystem::path(path).filename().wstring(); }

std::vector<traykeep::Entry> read(HKEY root) {
    std::vector<traykeep::Entry> out;
    wchar_t sub[64];
    for (DWORD i = 0;; ++i) {
        DWORD n = ARRAYSIZE(sub);
        const LSTATUS r = RegEnumKeyExW(root, i, sub, &n, nullptr, nullptr, nullptr, nullptr);
        if (r == ERROR_NO_MORE_ITEMS) break;
        if (r != ERROR_SUCCESS) continue;
        traykeep::Entry e;
        e.id = _wcstoui64(sub, nullptr, 10);
        if (!e.id) continue;
        wchar_t path[1024]{};
        DWORD size = sizeof path;
        if (RegGetValueW(root, sub, L"ExecutablePath", RRF_RT_REG_SZ, nullptr, path, &size) != ERROR_SUCCESS) continue;
        e.path = path;
        DWORD v = 0;
        size = sizeof v;
        e.promoted = RegGetValueW(root, sub, L"IsPromoted", RRF_RT_REG_DWORD, nullptr, &v, &size) == ERROR_SUCCESS && v;
        const std::wstring real = realPath(e.path);
        e.exists = real.empty() || GetFileAttributesW(real.c_str()) != INVALID_FILE_ATTRIBUTES;
        out.push_back(std::move(e));
    }
    return out;
}

std::vector<uint64_t> readOrder(HKEY root) {
    DWORD size = 0;
    if (RegGetValueW(root, nullptr, L"UIOrderList", RRF_RT_REG_BINARY, nullptr, nullptr, &size) != ERROR_SUCCESS) return {};
    std::vector<uint8_t> b(size);
    if (RegGetValueW(root, nullptr, L"UIOrderList", RRF_RT_REG_BINARY, nullptr, b.data(), &size) != ERROR_SUCCESS) return {};
    b.resize(size);
    return traykeep::decode(b);
}

void place(std::vector<uint64_t> &order, uint64_t id, uint64_t after) {
    order.erase(std::remove(order.begin(), order.end(), id), order.end());
    auto at = order.begin();
    if (after) {
        at = std::find(order.begin(), order.end(), after);
        if (at != order.end()) ++at;
    }
    order.insert(at, id);
}

void pass(HKEY root, std::set<uint64_t> &known, std::vector<traykeep::App> &apps, std::map<uint64_t, Held> &held) {
    const auto entries = read(root);
    const auto order = readOrder(root);
    traykeep::Plan p = traykeep::plan(entries, known, order, apps);
    std::map<uint64_t, const traykeep::Entry *> byId;
    for (const auto &e : entries) byId[e.id] = &e;
    const ULONGLONG now = GetTickCount64();

    for (const auto &[id, v] : p.promote) {
        held[id].hasPromoted = true;
        held[id].promoted = v;
        held[id].until = now + kHold;
        note(std::wstring(v ? L"shown " : L"kept hidden ") + name(byId[id]->path));
    }
    for (const auto &[id, old] : p.moved) {
        const auto it = std::find(p.order.begin(), p.order.end(), id);
        held[id].hasAfter = true;
        held[id].after = it == p.order.begin() ? 0 : *(it - 1);
        held[id].until = now + kHold;
        note(L"in the place of its old version: " + byId[id]->path + L" (was " + byId[old]->path + L")");
    }
    for (uint64_t id : p.restored) {
        const auto it = std::find(p.order.begin(), p.order.end(), id);
        held[id].hasAfter = true;
        held[id].after = it == p.order.begin() ? 0 : *(it - 1);
        held[id].until = now + kHold;
        note(L"back where its app stood: " + byId[id]->path);
    }
    // Explorer may write the key or the list again just after: what was decided stands for a while
    for (auto it = held.begin(); it != held.end();) {
        const auto e = byId.find(it->first);
        if (it->second.until < now || e == byId.end()) {
            it = held.erase(it);
            continue;
        }
        const Held &h = it->second;
        const bool planned = std::any_of(p.promote.begin(), p.promote.end(), [&](const auto &x) { return x.first == it->first; });
        if (h.hasPromoted && !planned && e->second->promoted != h.promoted) p.promote.emplace_back(it->first, h.promoted);
        if (h.hasAfter && (!h.after || byId.count(h.after))) {
            const auto at = std::find(p.order.begin(), p.order.end(), it->first);
            const bool right = at != p.order.end() && (h.after ? at != p.order.begin() && *(at - 1) == h.after : at == p.order.begin());
            if (!right) {
                place(p.order, it->first, h.after);
                p.orderChanged = true;
            }
        }
        ++it;
    }

    for (const auto &[id, v] : p.promote) {
        const DWORD d = v;
        RegSetKeyValueW(root, std::to_wstring(id).c_str(), L"IsPromoted", REG_DWORD, &d, sizeof d);
    }
    for (uint64_t id : p.remove) {
        note(L"forgot " + byId[id]->path + L" (gone from disk)");
        RegDeleteKeyW(root, std::to_wstring(id).c_str());
    }
    if (p.orderChanged && p.order != order) {
        const auto b = traykeep::encode(p.order);
        RegSetValueExW(root, L"UIOrderList", 0, REG_BINARY, b.data(), static_cast<DWORD>(b.size()));
    }

    std::set<uint64_t> now_known;
    for (const auto &e : entries) now_known.insert(e.id);
    for (uint64_t id : p.remove) now_known.erase(id);
    if (now_known != known) {
        known = std::move(now_known);
        saveKnown(known);
    }

    // each app as it is now, its version aside, for one that comes back with no key to take over
    std::vector<traykeep::Entry> after;
    for (auto e : entries) {
        if (std::find(p.remove.begin(), p.remove.end(), e.id) != p.remove.end()) continue;
        for (const auto &[id, v] : p.promote)
            if (id == e.id) e.promoted = v;
        after.push_back(std::move(e));
    }
    auto now_apps = traykeep::remember(after, p.orderChanged ? p.order : order, apps);
    if (now_apps != apps) {
        apps = std::move(now_apps);
        saveApps(apps);
    }
}

// on its own thread for good: wakes up when the icons' keys change
void watch() {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    HKEY root;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kIcons, 0, KEY_READ | KEY_WRITE | KEY_NOTIFY, &root) != ERROR_SUCCESS) return;
    const HANDLE changed = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    std::set<uint64_t> known;
    std::vector<traykeep::App> apps = loadApps();
    std::map<uint64_t, Held> held;
    if (!loadKnown(known)) {
        for (const auto &e : read(root)) known.insert(e.id);
        saveKnown(known);
    }
    for (;;) {
        RegNotifyChangeKeyValue(root, TRUE, REG_NOTIFY_CHANGE_NAME | REG_NOTIFY_CHANGE_LAST_SET, changed, TRUE);
        pass(root, known, apps, held);
        WaitForSingleObject(changed, INFINITE);
        Sleep(kSettle);
    }
}

}  // namespace keep

// menus in the system's mode: uxtheme's SetPreferredAppMode (135) and FlushMenuThemes (136), by ordinal
void darkMenus() {
    const HMODULE ux = LoadLibraryExW(L"uxtheme.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!ux) return;
    if (const auto set = reinterpret_cast<int(WINAPI *)(int)>(GetProcAddress(ux, MAKEINTRESOURCEA(135)))) set(1);
    if (const auto flush = reinterpret_cast<void(WINAPI *)()>(GetProcAddress(ux, MAKEINTRESOURCEA(136)))) flush();
}

void menu(int x, int y) {
    darkMenus();
    wchar_t label[64];
    wsprintfW(label, L"Auto\t%02d:00 – %02d:00", schedule::kDayStart, schedule::kNightStart);
    const HMENU m = CreatePopupMenu();
    AppendMenuW(m, MF_STRING, Light, L"Light");
    AppendMenuW(m, MF_STRING, Dark, L"Dark");
    AppendMenuW(m, MF_STRING, Auto, label);
    CheckMenuRadioItem(m, Light, Auto, choice, MF_BYCOMMAND);
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, MF_STRING | (checking ? MF_GRAYED : 0), kUpdate, barch.available() ? L"Update BArch" : L"Check for BArch updates");
    AppendMenuW(m, MF_STRING | (startsWithWindows() ? MF_CHECKED : 0), kStartup, L"Start with Windows");
    AppendMenuW(m, MF_STRING, kQuit, L"Quit");
    SetForegroundWindow(window);          // or it stays open after a click elsewhere
    const UINT c = TrackPopupMenuEx(m, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON, x, y, window, nullptr);
    PostMessageW(window, WM_NULL, 0, 0);
    DestroyMenu(m);
    if (c >= Light && c <= Auto) choose(static_cast<Choice>(c));
    else if (c == kStartup) setStartup(!startsWithWindows());
    else if (c == kUpdate) look(barch.available() ? Ask::Updated : Ask::Menu);
    else if (c == kQuit) DestroyWindow(window);
}

LRESULT CALLBACK onMessage(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == taskbarCreated && m != 0) {
        tray(NIM_ADD);
        return 0;
    }
    switch (m) {
    case kTray:
        if (LOWORD(l) == NIN_SELECT || LOWORD(l) == NIN_KEYSELECT || LOWORD(l) == WM_CONTEXTMENU)
            menu(static_cast<short>(LOWORD(w)), static_cast<short>(HIWORD(w)));
        else if (LOWORD(l) == NIN_BALLOONUSERCLICK && barch.available()) look(Ask::Updated);
        return 0;
    case kChecked: {
        const std::unique_ptr<update::Status> s(reinterpret_cast<update::Status *>(l));
        checked(static_cast<Ask>(w), *s);
        return 0;
    }
    case kChoose:
        if (w >= Light && w <= Auto) choose(static_cast<Choice>(w));
        return 0;
    case WM_TIMER:
        if (w == kTimer) applyAuto(false);
        return 0;
    case WM_TIMECHANGE:
        applyAuto(false);
        return 0;
    case WM_QUERYENDSESSION:
        // the logoff waits while what is only here goes to GitHub (autosync.sh answers at once when there is nothing);
        // Windows shows the reason after a few seconds, with its own button to go on without it
        if (!(l & ENDSESSION_CLOSEAPP)) {
            ShutdownBlockReasonCreate(h, L"Saving BArch to GitHub…");
            if (const HANDLE p = update::autosync(L"push")) {
                WaitForSingleObject(p, kSaveMs);
                CloseHandle(p);
            }
            ShutdownBlockReasonDestroy(h);
        }
        return TRUE;
    case WM_POWERBROADCAST:
        if (w == PBT_APMRESUMEAUTOMATIC) applyAuto(false);
        return TRUE;
    case WM_WTSSESSION_CHANGE:
        if (w == WTS_SESSION_UNLOCK) applyAuto(false);
        return 0;
    case kApply:
        refreshAll();
        return 0;
    case kRendered:
        if (rendererWait) UnregisterWait(rendererWait);
        if (renderer) CloseHandle(renderer);
        renderer = rendererWait = nullptr;
        applyLook();
        return 0;
    case WM_SETTINGCHANGE:
        if (l && lstrcmpW(reinterpret_cast<const wchar_t *>(l), L"ImmersiveColorSet") == 0) {
            tray(NIM_MODIFY);
            refreshAll();
        }
        return 0;
    case WM_DESTROY: {
        NOTIFYICONDATAW n{};
        n.cbSize = sizeof n;
        n.hWnd = h;
        n.uID = 1;
        Shell_NotifyIconW(NIM_DELETE, &n);
        WTSUnRegisterSessionNotification(h);
        PostQuitMessage(0);
        return 0;
    }
    }
    return DefWindowProcW(h, m, w, l);
}

}  // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
    const std::string arg = __argc > 1 ? std::filesystem::path(__wargv[1]).string() : std::string();
    const Choice asked = parse(arg);
    const HANDLE mutex = CreateMutexW(nullptr, TRUE, L"Local\\BArchTheme");
    if (!mutex || GetLastError() == ERROR_ALREADY_EXISTS) {
        const HWND other = FindWindowW(kClass, nullptr);
        if (other && asked) PostMessageW(other, kChoose, asked, 0);
        if (other && arg == "apply") PostMessageW(other, kApply, 0, 0);
        return other ? 0 : 1;
    }
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);     // IDesktopWallpaper
    ULONG_PTR gdi = 0;
    const Gdiplus::GdiplusStartupInput input;
    Gdiplus::GdiplusStartup(&gdi, &input, nullptr);

    taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
    WNDCLASSW c{};
    c.lpfnWndProc = onMessage;
    c.hInstance = instance;
    c.lpszClassName = kClass;
    RegisterClassW(&c);
    // a top-level window that is never shown: message-only ones do not get broadcasts
    window = CreateWindowExW(0, kClass, L"", WS_OVERLAPPED, 0, 0, 0, 0, nullptr, nullptr, instance, nullptr);
    if (!window) return 1;
    WTSRegisterSessionNotification(window, NOTIFY_FOR_THIS_SESSION);
    SetProcessShutdownParameters(0x3FF, 0);          // asked before the other programs, while everything still runs

    const Choice saved = load();
    if (!saved) setStartup(true);          // the first run
    choice = asked ? asked : saved ? saved : Auto;
    tray(NIM_ADD);
    choose(choice);
    if (!update::script().empty()) look(Ask::Startup);
    std::thread(keep::watch).detach();
    refreshAll();

    MSG m;
    while (GetMessageW(&m, nullptr, 0, 0) > 0) {
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    if (icon) DestroyIcon(icon);
    Gdiplus::GdiplusShutdown(gdi);
    return 0;
}
