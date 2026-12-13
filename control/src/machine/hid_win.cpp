#include "hid.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <hidsdi.h>
#include <setupapi.h>

#include <algorithm>
#include <array>

namespace hid {
namespace {

Error winError(const std::string &what) { return Error(what + " (Windows error " + std::to_string(GetLastError()) + ")"); }

struct Handle {
    HANDLE h = INVALID_HANDLE_VALUE;
    explicit Handle(HANDLE v) : h(v) {}
    Handle(const Handle &) = delete;
    Handle &operator=(const Handle &) = delete;
    ~Handle() { if (ok()) CloseHandle(h); }
    bool ok() const { return h != INVALID_HANDLE_VALUE && h != nullptr; }
};

// shared both ways: the vendor's own program may have it open too
HANDLE openPath(const std::string &path, DWORD access) {
    return CreateFileA(path.c_str(), access, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
}

uint32_t usageOf(HANDLE h) {
    PHIDP_PREPARSED_DATA data = nullptr;
    if (!HidD_GetPreparsedData(h, &data)) return 0;
    HIDP_CAPS caps{};
    const NTSTATUS st = HidP_GetCaps(data, &caps);
    HidD_FreePreparsedData(data);
    return st == HIDP_STATUS_SUCCESS ? static_cast<uint32_t>(caps.UsagePage) << 16 | caps.Usage : 0;
}

class WinHid final : public Device {
public:
    WinHid(const std::string &path, bool numbered)
        : m_dev(openPath(path, GENERIC_READ | GENERIC_WRITE)), m_event(CreateEventW(nullptr, TRUE, FALSE, nullptr)), m_skip(numbered ? 0 : 1) {
        if (!m_dev.ok()) throw winError("cannot open the device");
        if (!m_event.ok()) throw winError("cannot create an event");
        PHIDP_PREPARSED_DATA data = nullptr;
        if (!HidD_GetPreparsedData(m_dev.h, &data)) throw winError("cannot read the device's description");
        HIDP_CAPS caps{};
        const NTSTATUS st = HidP_GetCaps(data, &caps);
        HidD_FreePreparsedData(data);
        const USHORT size = static_cast<USHORT>(kReport + m_skip);
        if (st != HIDP_STATUS_SUCCESS || caps.InputReportByteLength != size || caps.OutputReportByteLength != size)
            throw Error("unexpected report size");
    }

    void write(std::span<const uint8_t, kReport> report) override {
        std::array<uint8_t, kReport + 1> buf{};          // report id 0 (none), then the report; or the report as it is
        std::copy(report.begin(), report.end(), buf.begin() + m_skip);
        OVERLAPPED ov{};
        ov.hEvent = m_event.h;
        ResetEvent(m_event.h);
        if (!WriteFile(m_dev.h, buf.data(), static_cast<DWORD>(kReport + m_skip), nullptr, &ov) && GetLastError() != ERROR_IO_PENDING)
            throw winError("write failed");
        if (!finish(ov, 1000)) throw Error("write timed out");
    }

    std::optional<std::vector<uint8_t>> read(int timeoutMs) override {
        std::array<uint8_t, kReport + 1> buf{};
        OVERLAPPED ov{};
        ov.hEvent = m_event.h;
        ResetEvent(m_event.h);
        if (!ReadFile(m_dev.h, buf.data(), static_cast<DWORD>(kReport + m_skip), nullptr, &ov) && GetLastError() != ERROR_IO_PENDING)
            throw winError("read failed");
        const auto n = finish(ov, static_cast<DWORD>(std::max(0, timeoutMs)));
        if (!n || *n < m_skip) return std::nullopt;
        return std::vector<uint8_t>(buf.begin() + m_skip, buf.begin() + *n);      // without a report id 0
    }

    void drain() override { HidD_FlushQueue(m_dev.h); }

    std::vector<uint8_t> feature(std::span<const uint8_t, kReport> report) override {
        std::array<uint8_t, kReport + 1> buf{};
        std::copy(report.begin(), report.end(), buf.begin() + 1);
        if (!HidD_SetFeature(m_dev.h, buf.data(), static_cast<ULONG>(buf.size()))) throw winError("feature write failed");
        buf.fill(0);
        if (!HidD_GetFeature(m_dev.h, buf.data(), static_cast<ULONG>(buf.size()))) throw winError("feature read failed");
        return {buf.begin() + 1, buf.end()};
    }

private:
    // how many bytes moved; nothing on a timeout. The buffers are the caller's, so a request that did
    // not finish is cancelled and waited for before returning
    std::optional<DWORD> finish(OVERLAPPED &ov, DWORD timeoutMs) {
        DWORD n = 0;
        if (WaitForSingleObject(m_event.h, timeoutMs) != WAIT_OBJECT_0) CancelIoEx(m_dev.h, &ov);
        if (GetOverlappedResult(m_dev.h, &ov, &n, TRUE)) return n;
        if (GetLastError() == ERROR_OPERATION_ABORTED) return std::nullopt;
        throw winError("the device did not complete the request");
    }

    Handle m_dev;
    Handle m_event;
    const DWORD m_skip;          // 1: the report id 0 the device does not have
};

class WinFeatures final : public Features {
public:
    explicit WinFeatures(const std::string &path) : m_dev(openPath(path, GENERIC_READ | GENERIC_WRITE)) {
        if (!m_dev.ok()) throw winError("cannot open the device");
        PHIDP_PREPARSED_DATA data = nullptr;
        if (!HidD_GetPreparsedData(m_dev.h, &data)) throw winError("cannot read the device's description");
        HIDP_CAPS caps{};
        const NTSTATUS st = HidP_GetCaps(data, &caps);
        HidD_FreePreparsedData(data);
        if (st != HIDP_STATUS_SUCCESS) throw Error("cannot read the device's description");
        m_size = caps.FeatureReportByteLength;
        m_out = caps.OutputReportByteLength;
    }

    // Windows takes a feature report only at the length the device declares
    void set(std::span<const uint8_t> report) override {
        if (report.empty() || report.size() > m_size) throw Error("feature report of the wrong length");
        std::vector<uint8_t> buf(m_size);
        std::copy(report.begin(), report.end(), buf.begin());
        if (!HidD_SetFeature(m_dev.h, buf.data(), static_cast<ULONG>(buf.size()))) throw winError("feature write failed");
    }

    std::vector<uint8_t> get(uint8_t id, size_t size) override {
        std::vector<uint8_t> buf(m_size);
        buf[0] = id;
        if (!HidD_GetFeature(m_dev.h, buf.data(), static_cast<ULONG>(buf.size()))) throw winError("feature read failed");
        buf.resize(std::min(size, buf.size()));
        return buf;
    }

    // one output report at its own length, through the control pipe
    void output(std::span<const uint8_t> report) override {
        std::vector<uint8_t> buf(report.begin(), report.end());
        if (buf.empty() || !HidD_SetOutputReport(m_dev.h, buf.data(), static_cast<ULONG>(buf.size()))) throw winError("output report failed");
    }

    std::vector<uint8_t> input(uint8_t id, size_t size) override {
        std::vector<uint8_t> buf(size);
        buf[0] = id;
        if (!HidD_GetInputReport(m_dev.h, buf.data(), static_cast<ULONG>(buf.size()))) throw winError("input report failed");
        return buf;
    }

    // through the interrupt pipe, padded to the longest output report: Windows takes no other length
    void write(std::span<const uint8_t> report) override {
        if (report.empty() || report.size() > m_out) throw Error("output report of the wrong length");
        std::vector<uint8_t> buf(m_out);
        std::copy(report.begin(), report.end(), buf.begin());
        OVERLAPPED ov{};
        Handle event(CreateEventW(nullptr, TRUE, FALSE, nullptr));
        ov.hEvent = event.h;
        if (!WriteFile(m_dev.h, buf.data(), static_cast<DWORD>(buf.size()), nullptr, &ov) && GetLastError() != ERROR_IO_PENDING)
            throw winError("write failed");
        DWORD n = 0;
        if (WaitForSingleObject(event.h, 2000) != WAIT_OBJECT_0) CancelIoEx(m_dev.h, &ov);
        if (!GetOverlappedResult(m_dev.h, &ov, &n, TRUE)) throw winError("write did not complete");
    }

private:
    Handle m_dev;
    size_t m_size = 0, m_out = 0;
};

class WinListener final : public Listener {
public:
    explicit WinListener(const std::string &path)
        : m_dev(openPath(path, GENERIC_READ)), m_event(CreateEventW(nullptr, TRUE, FALSE, nullptr)), m_stop(CreateEventW(nullptr, TRUE, FALSE, nullptr)) {
        if (!m_dev.ok()) throw winError("cannot open the device");
        if (!m_event.ok() || !m_stop.ok()) throw winError("cannot create an event");
    }

    std::optional<std::vector<uint8_t>> next() override {
        std::vector<uint8_t> buf(kReport + 1);
        OVERLAPPED ov{};
        ov.hEvent = m_event.h;
        ResetEvent(m_event.h);
        if (!ReadFile(m_dev.h, buf.data(), static_cast<DWORD>(buf.size()), nullptr, &ov) && GetLastError() != ERROR_IO_PENDING)
            throw winError("read failed");
        const std::array<HANDLE, 2> events{m_stop.h, m_event.h};
        const bool stopped = WaitForMultipleObjects(2, events.data(), FALSE, INFINITE) == WAIT_OBJECT_0;
        if (stopped) CancelIoEx(m_dev.h, &ov);
        DWORD n = 0;
        const bool ok = GetOverlappedResult(m_dev.h, &ov, &n, TRUE);      // waited for: the buffer is ours again
        if (stopped) return std::nullopt;
        if (!ok) throw winError("read failed");
        buf.resize(n);
        return buf;
    }

    void stop() override { SetEvent(m_stop.h); }

private:
    Handle m_dev, m_event, m_stop;
};

}  // namespace

std::optional<Found> find(uint16_t vendor, std::span<const uint16_t> products, uint32_t usage) {
    GUID guid;
    HidD_GetHidGuid(&guid);
    const HDEVINFO set = SetupDiGetClassDevsA(&guid, nullptr, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (set == INVALID_HANDLE_VALUE) return std::nullopt;
    std::optional<Found> found;
    SP_DEVICE_INTERFACE_DATA itf{};
    itf.cbSize = sizeof itf;
    for (DWORD i = 0; !found && SetupDiEnumDeviceInterfaces(set, nullptr, &guid, i, &itf); i++) {
        DWORD size = 0;
        SetupDiGetDeviceInterfaceDetailA(set, &itf, nullptr, 0, &size, nullptr);
        if (size < sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_A)) continue;
        std::vector<uint8_t> buf(size);
        auto *detail = reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_A *>(buf.data());
        detail->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_A);
        if (!SetupDiGetDeviceInterfaceDetailA(set, &itf, detail, size, nullptr, nullptr)) continue;
        const Handle h(openPath(detail->DevicePath, 0));        // its ids only: no access asked for
        HIDD_ATTRIBUTES at{};
        at.Size = sizeof at;
        if (!h.ok() || !HidD_GetAttributes(h.h, &at) || at.VendorID != vendor) continue;
        if (std::find(products.begin(), products.end(), at.ProductID) == products.end()) continue;
        if (usage && usageOf(h.h) != usage) continue;
        found = Found{detail->DevicePath, at.ProductID};
    }
    SetupDiDestroyDeviceInfoList(set);
    return found;
}

std::unique_ptr<Device> open(const std::string &path, bool numbered) { return std::make_unique<WinHid>(path, numbered); }
std::unique_ptr<Features> features(const std::string &path) { return std::make_unique<WinFeatures>(path); }
std::unique_ptr<Listener> listen(const std::string &path) { return std::make_unique<WinListener>(path); }

}  // namespace hid
