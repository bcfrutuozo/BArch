// barch-lightsd (Windows): the lights of the whole machine and the mouse's bound keys, with no window. BArch
// Control starts it and registers it at logon while "Control the lights" is on; off, it gives the devices back and leaves.
#include "lightsd.h"

#include "lightsettings.h"
#include "recorder.h"
#include "server.h"

#include <QCoreApplication>

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <dbt.h>

static LightsService *service = nullptr;
static perf::Background *recorder = nullptr;

// a top-level window that is never shown: message-only ones do not hear of devices
static LRESULT CALLBACK onMessage(HWND h, UINT m, WPARAM w, LPARAM l) {
    const bool device = m == WM_DEVICECHANGE && w == DBT_DEVNODES_CHANGED;
    const bool resume = m == WM_POWERBROADCAST && w == PBT_APMRESUMEAUTOMATIC;
    if (service && (device || resume)) service->devicesChanged();
    // shutdown, restart or logoff (WM_ENDSESSION, the process ends after it returns) and sleep: the screen's clock
    const bool ending = m == WM_ENDSESSION && w == TRUE;
    const bool sleeping = m == WM_POWERBROADCAST && w == PBT_APMSUSPEND;
    if (service && (ending || sleeping)) service->farewell();
    if (recorder && ending) recorder->end();
    if (m == WM_QUERYENDSESSION) return TRUE;
    return DefWindowProcW(h, m, w, l);
}

int main(int argc, char *argv[]) {
    const HANDLE mutex = CreateMutexW(nullptr, TRUE, lightsettings::kMutex);
    if (!mutex || GetLastError() == ERROR_ALREADY_EXISTS) return 0;

    QCoreApplication app(argc, argv);
    LightsService s;
    service = &s;
    perf::Background recording;          // every game's frames and use (src/perf)
    recorder = &recording;
    const deep::Server deep;          // what only an Administrator may read, while the Monitor asks (src/deep)

    WNDCLASSW c{};
    c.lpfnWndProc = onMessage;
    c.hInstance = GetModuleHandleW(nullptr);
    c.lpszClassName = L"BArchLights";
    RegisterClassW(&c);
    CreateWindowExW(0, c.lpszClassName, L"", WS_OVERLAPPED, 0, 0, 0, 0, nullptr, nullptr, c.hInstance, nullptr);

    const int code = QCoreApplication::exec();
    service = nullptr;
    recorder = nullptr;
    return code;
}
