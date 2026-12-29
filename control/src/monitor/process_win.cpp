// What can be asked of a process on Windows, and done to it (table.h)
#include "process_win.h"
#include "table.h"

#include <QDateTime>
#include <QDir>
#include <QMutex>

#include <dwmapi.h>
#include <shellapi.h>
#include <winsvc.h>
#include <winver.h>

#include <algorithm>
#include <atomic>
#include <vector>

namespace monitor {
namespace windows {

QByteArray everyone() {
    static const auto query = nt<QuerySystem>("NtQuerySystemInformation");
    static std::atomic<ULONG> guess{1 << 20};          // what it took the last time
    QByteArray b;
    for (int i = 0; query && i < 6; ++i) {
        b.resize(guess);
        ULONG size = 0;
        const NTSTATUS r = query(5, b.data(), ULONG(b.size()), &size);
        if (r >= 0) { b.resize(size); return b; }
        if (r != NTSTATUS(0xC0000004)) break;          // too small
        guess = std::max<ULONG>(size, guess) + (128 << 10);
    }
    return {};
}
static QString withLetter(const QString &native) {          // \Device\HarddiskVolume3\x is C:\x
    static QHash<QString, QString> known;
    static QMutex lock;
    const QString volume = native.section('\\', 0, 2);
    const QMutexLocker held(&lock);
    if (!known.contains(volume)) {
        for (wchar_t c = 'A'; c <= 'Z'; ++c) { const wchar_t drive[] = {c, ':', 0}; wchar_t to[512]{}; if (QueryDosDeviceW(drive, to, 512)) known.insert(QString::fromWCharArray(to), QString(QChar(c)) + ':'); }
        if (!known.contains(volume)) known[volume] = volume;
    }
    return known[volume] + native.mid(volume.size());
}
QString pathOf(int pid) {
    static const auto query = nt<QuerySystem>("NtQuerySystemInformation");
    struct { HANDLE pid; UNICODE_STRING name; } ask{};
    std::vector<wchar_t> b(1024);
    ask.pid = HANDLE(quintptr(pid));
    ask.name.Buffer = b.data();
    ask.name.MaximumLength = USHORT(b.size() * sizeof(wchar_t));
    if (!query || query(88, &ask, sizeof ask, nullptr) < 0 || !ask.name.Length) return {};
    return withLetter(QString::fromWCharArray(ask.name.Buffer, ask.name.Length / 2));
}
QString commandOf(HANDLE process) {
    static const auto query = nt<QueryProcess>("NtQueryInformationProcess");
    ULONG size = 0;
    if (!query) return {};
    query(process, 60, nullptr, 0, &size);
    if (size < sizeof(UNICODE_STRING) || size > 1 << 20) return {};
    std::vector<BYTE> b(size);
    if (query(process, 60, b.data(), size, &size) < 0) return {};
    const auto *s = reinterpret_cast<const UNICODE_STRING *>(b.data());
    return QString::fromWCharArray(s->Buffer, s->Length / 2).trimmed();
}
Said said(const QString &exe) {
    static QHash<QString, Said> known;
    static QMutex lock;
    { const QMutexLocker held(&lock); if (const auto i = known.constFind(exe); i != known.cend()) return *i; }
    Said s;
    DWORD none = 0;
    std::vector<BYTE> b(exe.isEmpty() ? 0 : GetFileVersionInfoSizeW(wide(exe), &none));
    struct Language { WORD language, page; } *l = nullptr;
    UINT n = 0;
    if (!b.empty() && GetFileVersionInfoW(wide(exe), 0, DWORD(b.size()), b.data()) && VerQueryValueW(b.data(), L"\\VarFileInfo\\Translation", reinterpret_cast<void **>(&l), &n) && n >= sizeof(Language)) {
        const auto text = [&](const char *key) {
            wchar_t *t = nullptr;
            UINT size = 0;
            const QString at = QString("\\StringFileInfo\\%1%2\\%3").arg(l->language, 4, 16, QChar('0')).arg(l->page, 4, 16, QChar('0')).arg(key);
            return VerQueryValueW(b.data(), wide(at), reinterpret_cast<void **>(&t), &size) && size ? QString::fromWCharArray(t).trimmed() : QString();
        };
        s = {text("FileDescription"), text("CompanyName"), text("ProductVersion")};
    }
    const QMutexLocker held(&lock);
    return known[exe] = s;
}
QImage picture(const QString &exe, int size) {
    HICON icon = nullptr;
    if (PrivateExtractIconsW(wide(QDir::toNativeSeparators(exe)), 0, size, size, &icon, nullptr, 1, 0) != 1 || !icon) return {};
    const QImage i = QImage::fromHICON(icon);
    DestroyIcon(icon);
    return i;
}
QHash<int, QStringList> services() {
    QHash<int, QStringList> out;
    const SC_HANDLE m = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_ENUMERATE_SERVICE);
    if (!m) return out;
    DWORD size = 0, n = 0, from = 0;
    EnumServicesStatusExW(m, SC_ENUM_PROCESS_INFO, SERVICE_WIN32, SERVICE_ACTIVE, nullptr, 0, &size, &n, &from, nullptr);
    std::vector<BYTE> b(size + 4096);
    from = 0;
    if (EnumServicesStatusExW(m, SC_ENUM_PROCESS_INFO, SERVICE_WIN32, SERVICE_ACTIVE, b.data(), DWORD(b.size()), &size, &n, &from, nullptr)) {
        const auto *l = reinterpret_cast<const ENUM_SERVICE_STATUS_PROCESSW *>(b.data());
        for (DWORD i = 0; i < n; ++i) out[int(l[i].ServiceStatusProcess.dwProcessId)] << QString::fromWCharArray(l[i].lpDisplayName);
    }
    CloseServiceHandle(m);
    return out;
}
QList<HWND> windowsOf(const QList<int> &pids) {
    struct Ask { const QList<int> *pids; QList<HWND> out; } ask{&pids, {}};
    EnumWindows([](HWND w, LPARAM l) -> BOOL {
        auto &a = *reinterpret_cast<Ask *>(l);
        if (!IsWindowVisible(w) || GetWindow(w, GW_OWNER) || GetWindowTextLengthW(w) == 0 || GetWindowLongPtrW(w, GWL_EXSTYLE) & WS_EX_TOOLWINDOW) return TRUE;
        DWORD cloaked = 0, pid = 0;
        if (SUCCEEDED(DwmGetWindowAttribute(w, DWMWA_CLOAKED, &cloaked, sizeof cloaked)) && cloaked & DWM_CLOAKED_APP) return TRUE;          // by itself; on another desktop it is still there
        GetWindowThreadProcessId(w, &pid);
        if (a.pids->isEmpty() || a.pids->contains(int(pid))) a.out << w;
        return TRUE;
    }, reinterpret_cast<LPARAM>(&ask));
    return ask.out;
}

}  // namespace windows

using namespace windows;

QString userName(uint id) {
    static const QString me = qEnvironmentVariable("USERNAME");
    return id == 1 ? me : "Windows";
}
bool mine(const Process &p) { return p.user == 1; }

QString danger(const QString &id, const QString &kind) {
    static const QStringList vital{"csrss", "wininit", "winlogon", "services", "lsass", "smss", "svchost", "lsaiso"};
    if (vital.contains(id.toLower())) return "Windows itself runs on this one: the machine would stop with it.";
    if (id.compare("explorer", Qt::CaseInsensitive) == 0) return "This is the taskbar and the desktop: they go away until it starts again.";
    if (id.compare("dwm", Qt::CaseInsensitive) == 0) return "This draws every window: the screen goes black until it starts again.";
    if (id.compare("audiodg", Qt::CaseInsensitive) == 0) return "The sound stops until it starts again.";
    if (id == "barch-lightsd") return "This keeps the machine's lights and the mouse's buttons, and reads the processor's temperature.";
    if (kind == "system") return "This is a service of the system.";
    if (kind == "session") return "The session depends on this one.";
    return {};
}

static QString why(DWORD e) {
    if (e == ERROR_ACCESS_DENIED) return "It runs as an administrator or as Windows itself: this window may not touch it";
    wchar_t *t = nullptr;
    FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr, e, MAKELANGID(LANG_ENGLISH, SUBLANG_ENGLISH_US), reinterpret_cast<wchar_t *>(&t), 0, nullptr);
    const QString s = t ? QString::fromWCharArray(t).trimmed() : "Windows error " + QString::number(e);
    LocalFree(t);
    return s;
}
QString act(int pid, quint64 start, const QString &what) {
    const DWORD right = what == "kill" ? PROCESS_TERMINATE : what == "pause" || what == "go" ? PROCESS_SUSPEND_RESUME : what == "nicer" || what == "normal" ? PROCESS_SET_INFORMATION : 0;
    const HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | right, FALSE, DWORD(pid));
    if (!h) return GetLastError() == ERROR_INVALID_PARAMETER ? QString() : why(GetLastError());          // already gone
    FILETIME made{}, x{}, y{}, z{};
    QString error;
    if (GetProcessTimes(h, &made, &x, &y, &z) && number(made) == start && !number(x)) {          // the number may be another's by now
        BOOL vital = FALSE;
        if (what == "kill" || what == "pause") IsProcessCritical(h, &vital);
        if (vital) error = "Windows would stop with it: it is not touched";
        else if (what == "end") {
            const QList<HWND> l = windowsOf({pid});
            if (l.isEmpty()) error = "It has no window to be asked through: only forcing it ends it";
            for (const HWND w : l) if (!PostMessageW(w, WM_CLOSE, 0, 0)) error = why(GetLastError());
        } else if (what == "kill") { if (!TerminateProcess(h, 1) && GetLastError() != ERROR_ACCESS_DENIED) error = why(GetLastError()); }          // refused: it was ending already
        else if (what == "pause" || what == "go") {
            const auto f = nt<NTSTATUS(NTAPI *)(HANDLE)>(what == "pause" ? "NtSuspendProcess" : "NtResumeProcess");
            if (!f || f(h) < 0) error = "Windows refused";
        } else if ((what == "nicer" || what == "normal") && !SetPriorityClass(h, what == "nicer" ? BELOW_NORMAL_PRIORITY_CLASS : NORMAL_PRIORITY_CLASS)) error = why(GetLastError());
    }
    CloseHandle(h);
    return error;
}
QString act(const QList<Process> &l, const QString &what) {
    QString error;
    bool asked = false;
    for (const Process &p : l) {
        const QString e = act(p.pid, p.stat.start, what);
        if (e.isEmpty()) asked = true; else if (error.isEmpty() || windowsOf({p.pid}).size()) error = e;
    }
    return what == "end" && asked ? QString() : error;          // the one with the window closes the others
}

static QString folderOf(HANDLE h) {          // where it works: only itself knows, in its own memory
    static const auto query = nt<QueryProcess>("NtQueryInformationProcess");
    PROCESS_BASIC_INFORMATION b{};
    const auto read = [&](const void *at, void *to, SIZE_T n) { SIZE_T got = 0; return ReadProcessMemory(h, at, to, n, &got) && got == n; };
    BYTE *parameters = nullptr;
    UNICODE_STRING s{};
    BOOL old = FALSE;
    if (!query || (IsWow64Process(h, &old) && old) || query(h, ProcessBasicInformation, &b, sizeof b, nullptr) < 0 || !b.PebBaseAddress) return {};
    if (!read(reinterpret_cast<BYTE *>(b.PebBaseAddress) + 0x20, &parameters, sizeof parameters) || !read(parameters + 0x38, &s, sizeof s) || !s.Length || s.Length > 8192) return {};
    QString out(s.Length / 2, QChar(0));
    if (!read(s.Buffer, out.data(), s.Length)) return {};
    while (out.size() > 3 && out.endsWith('\\')) out.chop(1);
    return out;
}
QVariantList facts(const QList<Process> &l) {
    QVariantList out;
    const auto add = [&](const QString &k, const QString &v) { if (!v.isEmpty()) out << QVariantMap{{"k", k}, {"v", v}}; };
    const Process &p = l.first();
    if (p.stat.start) { const QDateTime since = QDateTime::fromMSecsSinceEpoch(qint64(p.stat.start / 10000) - 11644473600000LL); add("Started", since.toString(since.date() == QDate::currentDate() ? "HH:mm" : "yyyy-MM-dd HH:mm")); }
    const Said who = said(p.exe);
    if (l.size() == 1) {
        QString parent;
        ULONG handles = 0;
        double promised = 0;
        windows::each(everyone(), [&](const Entry &e, const Thread *) {
            const int pid = int(quintptr(e.pid));
            if (pid == p.parent && quint64(e.made.QuadPart) <= p.stat.start) parent = QString::fromWCharArray(e.name.Buffer, e.name.Length / 2);
            if (pid == p.pid) { handles = e.handles; promised = double(e.promised); }
        });
        add("Process", QString::number(p.pid) + (parent.isEmpty() ? ", what started it has ended" : ", started by " + QString::number(p.parent) + ' ' + parent));
        add("Runs", services().value(p.pid).join(", "));
        add("Command", p.title);
        add("Program", p.exe);
        if (const HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_VM_READ, FALSE, DWORD(p.pid))) { add("Works in", folderOf(h)); CloseHandle(h); }
        add("Threads", QString::number(p.stat.threads));
        add("Open handles", QString::number(handles));
        if (promised > 0) add("Memory promised to it", QString::number(promised / 1048576, 'f', 1) + " MB");
        if (p.stat.nice) add("Priority", p.stat.nice > 0 ? "Below normal (gives way to others)" : "Above normal (before others)");
    } else {
        int threads = 0;
        for (const Process &q : l) threads += q.stat.threads;
        add("Processes", QString::number(l.size()) + ", " + QString::number(threads) + " threads");
        add("Program", p.exe);
    }
    add("Made by", who.maker);
    add("Version", who.version);
    add("User", userName(p.user));
    return out;
}

}  // namespace monitor
