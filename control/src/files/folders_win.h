// Windows opens folders here instead of in Explorer: the ones opened from the desktop or by other programs, the drives, and
// Win+E. Only for this user, nothing of Windows' own is changed: --off removes what --on wrote. Explorer goes on being the
// taskbar and the desktop, and opens what is no folder of a disk (the Recycle Bin, Control Panel).
#pragma once
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shlobj.h>

#include <string>

namespace files {

inline int foldersHere(bool on) {
    static const std::wstring classes = L"Software\\Classes\\", verb = L"barch.files";
    static const std::wstring winE = classes + L"CLSID\\{52205fd8-5dfb-447d-801a-d0b52f2e83e1}";          // what Win+E runs
    wchar_t exe[MAX_PATH]{};
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    const std::wstring program = L"\"" + std::wstring(exe) + L"\"";
    const auto set = [](const std::wstring &key, const wchar_t *name, const std::wstring &v) {
        return RegSetKeyValueW(HKEY_CURRENT_USER, key.c_str(), name, REG_SZ, v.c_str(), DWORD((v.size() + 1) * sizeof(wchar_t))) == ERROR_SUCCESS;
    };
    const auto drop = [](const std::wstring &key) { const LSTATUS s = RegDeleteTreeW(HKEY_CURRENT_USER, key.c_str()); return s == ERROR_SUCCESS || s == ERROR_FILE_NOT_FOUND; };
    bool ok = true;
    for (const wchar_t *kind : {L"Directory", L"Drive"}) {
        const std::wstring shell = classes + kind + L"\\shell", mine = shell + L"\\" + verb;
        if (on) {
            // "C:\" would take the quote after it along: "C:\." does not
            ok = set(mine, nullptr, L"Open in BArch Files") && set(mine, L"Icon", exe) && set(mine + L"\\command", nullptr, program + L" \"%1\\.\"") && set(shell, nullptr, verb) && ok;
            continue;
        }
        wchar_t now[64]{};
        DWORD n = sizeof now;
        if (RegGetValueW(HKEY_CURRENT_USER, shell.c_str(), nullptr, RRF_RT_REG_SZ, nullptr, now, &n) == ERROR_SUCCESS && verb == now)
            ok = RegDeleteKeyValueW(HKEY_CURRENT_USER, shell.c_str(), nullptr) == ERROR_SUCCESS && ok;
        ok = drop(mine) && ok;          // the other entries there are not ours
    }
    const std::wstring command = winE + L"\\shell\\opennewwindow\\command";
    // the empty DelegateExecute hides Windows' own, which would win over the command
    ok = (on ? set(command, nullptr, program) && set(command, L"DelegateExecute", L"") : drop(winE)) && ok;
    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
    return ok ? 0 : 1;
}

}  // namespace files
#endif
