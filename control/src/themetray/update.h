// BArch itself against GitHub, for the tray: scripts/update.sh in Git's bash, hidden to check, in a console to apply.
#pragma once
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <filesystem>
#include <sstream>
#include <string>

namespace update {

struct Status {
    bool ok = false;             // GitHub answered
    int behind = 0;
    bool pending = false;        // the last update has a step to redo
    std::string text, local;     // UTF-8: what is new, what is only here
    // for autosync.sh login: a step left over needs a click (a permission, BArch Control open), or it would fail at every logon
    bool automatic() const { return ok && !pending && (behind > 0 || !local.empty()); }
    bool available() const { return behind > 0 || pending; }
};

// the key=value lines of `update.sh check`
inline Status parse(const std::string &out) {
    Status s;
    std::istringstream in(out);
    for (std::string line; std::getline(in, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = line.substr(0, eq), value = line.substr(eq + 1);
        if (key == "behind") {
            s.behind = atoi(value.c_str());
            s.ok = true;
        } else if (key == "pending") s.pending = value == "1";
        else if (key == "text") s.text = value;
        else if (key == "local") s.local = value;
    }
    return s;
}

// this program runs from <repo>/control/build/windows/dist; empty when it does not
inline std::filesystem::path script() {
    wchar_t exe[MAX_PATH]{};
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    auto repo = std::filesystem::path(exe).parent_path();
    for (int i = 0; i < 4; ++i) repo = repo.parent_path();
    const auto file = repo / "scripts" / "update.sh";
    std::error_code e;
    return std::filesystem::exists(file, e) ? file : std::filesystem::path();
}

// Git for Windows' own, never the bash in the PATH (WSL's)
inline std::wstring bash() {
    wchar_t dir[MAX_PATH]{};
    DWORD n = sizeof dir;
    if (RegGetValueW(HKEY_LOCAL_MACHINE, LR"(SOFTWARE\GitForWindows)", L"InstallPath", RRF_RT_REG_SZ, nullptr, dir, &n) != ERROR_SUCCESS) return {};
    return std::wstring(dir) + LR"(\bin\bash.exe)";
}

// scripts/autosync.sh login|push, hidden, behind everything else in the CPU's queue; its process, or null
inline HANDLE autosync(const wchar_t *what) {
    const auto file = script();
    const auto sh = bash();
    if (file.empty() || sh.empty()) return nullptr;
    STARTUPINFOW si{};
    si.cb = sizeof si;
    PROCESS_INFORMATION pi{};
    std::wstring cmd = L"\"" + sh + L"\" \"" + (file.parent_path() / "autosync.sh").generic_wstring() + L"\" " + what;
    if (!CreateProcessW(sh.c_str(), cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW | BELOW_NORMAL_PRIORITY_CLASS, nullptr, nullptr, &si, &pi)) return nullptr;
    CloseHandle(pi.hThread);
    return pi.hProcess;
}

inline Status check() {
    const auto file = script();
    const auto sh = bash();
    if (file.empty() || sh.empty()) return {};
    SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, TRUE};
    HANDLE read = nullptr, write = nullptr;
    if (!CreatePipe(&read, &write, &sa, 0)) return {};
    SetHandleInformation(read, HANDLE_FLAG_INHERIT, 0);
    const HANDLE nul = CreateFileW(L"NUL", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, nullptr);
    STARTUPINFOW si{};
    si.cb = sizeof si;
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = nul;
    si.hStdOutput = write;
    si.hStdError = nul;
    PROCESS_INFORMATION pi{};
    std::wstring cmd = L"\"" + sh + L"\" \"" + file.generic_wstring() + L"\" check";
    const bool started = CreateProcessW(sh.c_str(), cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);
    CloseHandle(write);
    if (nul != INVALID_HANDLE_VALUE) CloseHandle(nul);
    std::string out;
    if (started) {
        char buf[4096];
        for (DWORD n = 0; ReadFile(read, buf, sizeof buf, &n, nullptr) && n;) out.append(buf, n);
        WaitForSingleObject(pi.hProcess, INFINITE);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
    CloseHandle(read);
    return parse(out);
}

// in its own console, which stays open at the end; returns when it is closed. It may replace this very program.
inline void apply() {
    const auto file = script();
    const auto sh = bash();
    if (file.empty() || sh.empty()) return;
    STARTUPINFOW si{};
    si.cb = sizeof si;
    wchar_t title[] = L"BArch update";
    si.lpTitle = title;
    PROCESS_INFORMATION pi{};
    std::wstring cmd = L"\"" + sh + LR"(" -c "bash \"$0\" apply; echo; read -rsn1 -p 'Press a key to close.'" ")" + file.generic_wstring() + L"\"";
    if (!CreateProcessW(sh.c_str(), cmd.data(), nullptr, nullptr, FALSE, CREATE_NEW_CONSOLE, nullptr, nullptr, &si, &pi)) return;
    WaitForSingleObject(pi.hProcess, INFINITE);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
}

}  // namespace update
