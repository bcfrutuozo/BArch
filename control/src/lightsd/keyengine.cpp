#include "keyengine.h"

#include <QDebug>

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <objbase.h>
#include <shellapi.h>

namespace {

using keynames::Kind;

INPUT keyInput(const keynames::Key &k, bool down) {
    INPUT in{};
    in.type = INPUT_KEYBOARD;
    in.ki.wScan = static_cast<WORD>(k.scan & 0xFF);
    in.ki.dwFlags = (down ? 0 : KEYEVENTF_KEYUP) | (k.scan & 0xFF00 ? KEYEVENTF_EXTENDEDKEY : 0);
    if (k.kind == Kind::Media) in.ki.wVk = k.vk;
    else in.ki.dwFlags |= KEYEVENTF_SCANCODE;          // the position: games read it, and the layout gives the rest its key
    return in;
}

INPUT mouseInput(const keynames::Key &k, bool down) {
    INPUT in{};
    in.type = INPUT_MOUSE;
    if (k.kind == Kind::Wheel) {
        in.mi.dwFlags = MOUSEEVENTF_WHEEL;
        in.mi.mouseData = static_cast<DWORD>(k.scan == 1 ? WHEEL_DELTA : -WHEEL_DELTA);
        return in;
    }
    int which = k.scan;
    if (which <= 2 && GetSystemMetrics(SM_SWAPBUTTON)) which = 3 - which;          // SendInput speaks of the physical ones
    switch (which) {
    case 1: in.mi.dwFlags = down ? MOUSEEVENTF_LEFTDOWN : MOUSEEVENTF_LEFTUP; break;
    case 2: in.mi.dwFlags = down ? MOUSEEVENTF_RIGHTDOWN : MOUSEEVENTF_RIGHTUP; break;
    case 3: in.mi.dwFlags = down ? MOUSEEVENTF_MIDDLEDOWN : MOUSEEVENTF_MIDDLEUP; break;
    default:
        in.mi.dwFlags = down ? MOUSEEVENTF_XDOWN : MOUSEEVENTF_XUP;
        in.mi.mouseData = which == 4 ? XBUTTON1 : XBUTTON2;
    }
    return in;
}

INPUT unicode(wchar_t c, bool down) {
    INPUT in{};
    in.type = INPUT_KEYBOARD;
    in.ki.wScan = c;
    in.ki.dwFlags = KEYEVENTF_UNICODE | (down ? 0 : KEYEVENTF_KEYUP);
    return in;
}

void launch(const std::wstring &what, const std::wstring &args) {
    wchar_t target[32768];
    const DWORD n = ExpandEnvironmentStringsW(what.c_str(), target, static_cast<DWORD>(std::size(target)));
    if (n == 0 || n > std::size(target)) return;
    const bool com = SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE));
    const std::wstring folder = QFileInfo(QString::fromWCharArray(target)).isAbsolute()
        ? QDir::toNativeSeparators(QFileInfo(QString::fromWCharArray(target)).absolutePath()).toStdWString() : std::wstring();
    SHELLEXECUTEINFOW s{};
    s.cbSize = sizeof s;
    s.fMask = SEE_MASK_NOASYNC | SEE_MASK_FLAG_NO_UI;
    s.lpFile = target;
    s.lpParameters = args.empty() ? nullptr : args.c_str();
    s.lpDirectory = folder.empty() ? nullptr : folder.c_str();          // games look for their files there
    s.nShow = SW_SHOWNORMAL;
    if (!ShellExecuteExW(&s)) qWarning() << "keys: could not open" << what << "Windows error" << GetLastError();
    if (com) CoUninitialize();
}

class WinSink final : public binds::Sink {
public:
    void key(int key, bool down) override {
        const auto &k = keynames::all()[static_cast<size_t>(key)];
        if (k.kind == Kind::Wheel && !down) return;
        INPUT in = k.kind == Kind::Button || k.kind == Kind::Wheel ? mouseInput(k, down) : keyInput(k, down);
        send({&in, 1});
    }

    void text(const std::string &utf8) override {
        std::vector<INPUT> all;
        const std::wstring w = QString::fromStdString(utf8).toStdWString();
        for (const wchar_t c : w) {
            if (c == L'\r') continue;
            const int k = c == L'\n' ? keynames::find("enter") : c == L'\t' ? keynames::find("tab") : -1;
            for (const bool down : {true, false})
                all.push_back(k < 0 ? unicode(c, down) : keyInput(keynames::all()[static_cast<size_t>(k)], down));
        }
        send(all);
    }

    void open(const std::string &target, const std::string &args) override {
        // it may take a while, and the keys do not wait
        std::thread(launch, QString::fromStdString(target).toStdWString(), QString::fromStdString(args).toStdWString()).detach();
    }

private:
    static void send(std::span<INPUT> in) {
        if (!in.empty()) SendInput(static_cast<UINT>(in.size()), in.data(), sizeof(INPUT));
    }
};

// the program in front: "game.exe"
QString foreground() {
    DWORD pid = 0;
    const HWND w = GetForegroundWindow();
    if (!w || !GetWindowThreadProcessId(w, &pid)) return {};
    const HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!p) return {};
    wchar_t path[1024];
    DWORD n = static_cast<DWORD>(std::size(path));
    const bool ok = QueryFullProcessImageNameW(p, 0, path, &n);
    CloseHandle(p);
    return ok ? QFileInfo(QString::fromWCharArray(path, static_cast<qsizetype>(n))).fileName().toLower() : QString();
}

}  // namespace

// ---------------------------------------------------------------- the engine

KeyEngine::KeyEngine() : m_config(std::make_shared<bindsettings::Config>()), m_thread([this] { run(); }) {}

KeyEngine::~KeyEngine() {
    {
        const std::lock_guard lock(m_mutex);
        m_stop = true;
    }
    m_wake.notify_one();
    m_thread.join();
}

void KeyEngine::setConfig(bindsettings::Config config) {
    const std::lock_guard lock(m_mutex);
    m_config = std::make_shared<const bindsettings::Config>(std::move(config));
}

void KeyEngine::key(int button, bool down) {
    {
        const std::lock_guard lock(m_mutex);
        m_events.push_back({button, down});
    }
    m_wake.notify_one();
}

void KeyEngine::run() {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);          // a game keeps the processor busy
    WinSink sink;
    binds::Player player(sink);
    // bound in one program only, elsewhere the wheel still clicks
    const int wheel = corsair::button("mouse3");
    auto click = std::make_shared<binds::Action>();
    click->kind = binds::Action::Kind::Keys;
    click->keys = {keynames::find("mouse3")};

    std::unique_lock lock(m_mutex);
    while (!m_stop) {
        const auto ready = [this] { return m_stop || !m_events.empty(); };
        if (const auto due = player.due()) m_wake.wait_until(lock, *due, ready);
        else m_wake.wait(lock, ready);
        const auto events = std::exchange(m_events, {});
        const auto config = m_config;
        lock.unlock();
        for (const Event e : events) {
            const auto now = std::chrono::steady_clock::now();
            if (!e.down) {
                player.release(e.button, now);
                continue;
            }
            auto action = bindsettings::lookup(*config, e.button, config->apps.empty() ? QString() : foreground());
            if (!action && e.button == wheel) action = click;
            player.press(e.button, action, now);
        }
        player.tick(std::chrono::steady_clock::now());
        lock.lock();
    }
    lock.unlock();
    player.clear();
}

// ---------------------------------------------------------------- the devices

void DeviceKeys::begin() {
    if (isRunning()) return;
    try {
        m_listener = corsair::listenKeys(m_product);
    } catch (const std::exception &e) {
        qWarning() << "keys:" << e.what();
        m_listener.reset();
        emit failed();
    }
    if (m_listener) start(QThread::TimeCriticalPriority);          // it only hands them on
}

void DeviceKeys::end() {
    if (m_listener) m_listener->stop();
    wait();
    m_listener.reset();
}

void DeviceKeys::run() {
    std::set<int> down;
    bool lightDown = false;
    try {
        while (const auto r = m_listener->next()) {
            if (r->empty() || (*r)[0] != 0x03) continue;
            if (m_product == corsair::kKeyboard) {
                const bool now = corsair::keyDown(*r, corsair::kLightKey);
                if (now && !lightDown) emit light();
                lightDown = now;
            }
            for (int b = 0; b < static_cast<int>(corsair::kButtons.size()); b++) {
                if (corsair::kButtons[b].product != m_product) continue;
                const bool now = corsair::keyDown(*r, corsair::kButtons[b].bit);
                if (now == down.contains(b)) continue;
                if (now) down.insert(b);
                else down.erase(b);
                m_engine.key(b, now);
            }
        }
    } catch (const std::exception &e) {          // unplugged, as a rule: an apply() starts it again
        qWarning() << "keys:" << e.what();
        emit failed();
    }
    for (const int b : down) m_engine.key(b, false);
}
