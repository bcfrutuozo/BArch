#include "look.h"

#include <QWindow>

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <dwmapi.h>

namespace {

constexpr const wchar_t *kPersonalize = LR"(Software\Microsoft\Windows\CurrentVersion\Themes\Personalize)";

bool light(const wchar_t *name) {
    DWORD v = 0, n = sizeof v;
    RegGetValueW(HKEY_CURRENT_USER, kPersonalize, name, RRF_RT_REG_DWORD, nullptr, &v, &n);
    return v != 0;
}

// AccentPalette: eight RGBA colors, Light 3 .. Dark 3 around the accent (index 3)
QColor accentShade(int index) {
    BYTE p[32]{};
    DWORD n = sizeof p;
    if (RegGetValueW(HKEY_CURRENT_USER, LR"(Software\Microsoft\Windows\CurrentVersion\Explorer\Accent)", L"AccentPalette",
                     RRF_RT_REG_BINARY, nullptr, p, &n) != ERROR_SUCCESS || n < 32)
        return {};
    return QColor(p[index * 4], p[index * 4 + 1], p[index * 4 + 2]);
}

}  // namespace

SystemLook::SystemLook(QObject *parent) : QObject(parent) { refresh(); }

bool SystemLook::lightTaskbar() { return light(L"SystemUsesLightTheme"); }

void SystemLook::refresh() {
    m_dark = !light(L"AppsUseLightTheme");
    const QColor a = accentShade(m_dark ? 1 : 4);
    m_accent = a.isValid() ? a : QColor(m_dark ? "#4cc2ff" : "#0067c0");
    if (m_window) dress(m_window);
    emit changed();
}

void SystemLook::dress(QWindow *w) {
    m_window = w;
    const HWND h = reinterpret_cast<HWND>(w->winId());
    const BOOL dark = m_dark;
    DwmSetWindowAttribute(h, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof dark);
    const DWM_WINDOW_CORNER_PREFERENCE corner = DWMWCP_ROUND;
    DwmSetWindowAttribute(h, DWMWA_WINDOW_CORNER_PREFERENCE, &corner, sizeof corner);
}
