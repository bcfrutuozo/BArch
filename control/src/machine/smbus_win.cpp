#include "smbus.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <array>
#include <cstring>
#include <string>
#include <vector>

namespace smbus {
namespace {

// ---------------------------------------------------------------- NvAPI (the graphics card)

// NvAPI's I2C functions are private: reached through nvapi_QueryInterface by id, as OpenRGB does
using QueryInterface = void *(*)(uint32_t);
using NvInitialize = int (*)();
using NvEnumGpus = int (*)(void **handles, int32_t *count);
using NvPciIds = int (*)(void *gpu, uint32_t *device, uint32_t *subsystem, uint32_t *revision, uint32_t *ext);

struct NvI2cInfo {          // NV_I2C_INFO_V3
    uint32_t version;
    uint32_t displayMask;
    uint8_t isDdcPort;
    uint8_t devAddress;          // 7-bit address << 1
    uint8_t *regAddress;
    uint32_t regAddressSize;
    uint8_t *data;
    uint32_t size;
    uint32_t speed;
    int32_t speedKhz;
    uint8_t portId;
    uint32_t isPortIdSet;
};
using NvI2c = int (*)(void *gpu, NvI2cInfo *info, uint32_t *unknown);

constexpr uint32_t kNvInitialize = 0x0150E828, kNvEnumGpus = 0xE5AC921F, kNvPciIds = 0x2DDFB66E;
constexpr uint32_t kNvI2cWrite = 0x283AC65A, kNvI2cRead = 0x4D7B0709;
constexpr uint32_t kNvidia = 0x10DE, kAsus = 0x1043;

class NvBus final : public Bus {
public:
    NvBus(void *gpu, NvI2c write, NvI2c read) : m_gpu(gpu), m_write(write), m_read(read) {}

    void write(uint8_t addr, uint8_t cmd, std::span<const uint8_t> data) override {
        if (data.empty() || data.size() > 2) throw Error("unsupported SMBus write");
        std::array<uint8_t, 2> buf{};
        std::copy(data.begin(), data.end(), buf.begin());
        if (transfer(m_write, addr, &cmd, buf.data(), static_cast<uint32_t>(data.size()))) throw Error("I2C write to the card failed");
    }

    uint8_t read(uint8_t addr, uint8_t cmd) override {
        uint8_t b = 0;
        if (transfer(m_read, addr, &cmd, &b, 1)) throw Error("I2C read from the card failed");
        return b;
    }

    bool present(uint8_t addr) override {
        uint8_t b = 0;
        return transfer(m_read, addr, nullptr, &b, 1) == 0;
    }

private:
    int transfer(NvI2c fn, uint8_t addr, uint8_t *cmd, uint8_t *data, uint32_t size) {
        NvI2cInfo info{};
        info.version = static_cast<uint32_t>(sizeof info) | 3u << 16;
        info.devAddress = static_cast<uint8_t>(addr << 1);
        info.regAddress = cmd;
        info.regAddressSize = cmd ? 1 : 0;
        info.data = data;
        info.size = size;
        info.speed = 0xFFFF;
        info.portId = 1;          // where the RGB controllers are
        info.isPortIdSet = 1;
        uint32_t unknown = 0;
        return fn(m_gpu, &info, &unknown);
    }

    void *m_gpu;
    NvI2c m_write, m_read;
};

// ---------------------------------------------------------------- PawnIO (the memory)

using PawnOpen = HRESULT(__stdcall *)(HANDLE *);
using PawnLoad = HRESULT(__stdcall *)(HANDLE, const UCHAR *, SIZE_T);
using PawnExecute = HRESULT(__stdcall *)(HANDLE, PCSTR, const ULONG64 *, SIZE_T, ULONG64 *, SIZE_T, SIZE_T *);
using PawnClose = HRESULT(__stdcall *)(HANDLE);

constexpr ULONG64 kRead = 1, kWrite = 0;
constexpr ULONG64 kByte = 1, kByteData = 2, kWordData = 3;          // SMBus transfer sizes, as Linux numbers them

std::wstring besideProgram(const wchar_t *name) {
    std::wstring path(MAX_PATH, L'\0');
    const DWORD n = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
    path.resize(n);
    return path.substr(0, path.find_last_of(L"\\/") + 1) + name;
}

std::vector<UCHAR> readFile(const std::wstring &path) {
    const HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return {};
    LARGE_INTEGER size{};
    std::vector<UCHAR> data;
    if (GetFileSizeEx(f, &size) && size.QuadPart > 0 && size.QuadPart < (1 << 20)) {
        data.resize(static_cast<size_t>(size.QuadPart));
        DWORD got = 0;
        if (!ReadFile(f, data.data(), static_cast<DWORD>(data.size()), &got, nullptr) || got != data.size()) data.clear();
    }
    CloseHandle(f);
    return data;
}

class PawnBus final : public Bus {
public:
    PawnBus() {
        try {
            init();
        } catch (...) {          // a constructor that throws gets no destructor
            release();
            throw;
        }
    }

    ~PawnBus() override { release(); }
    PawnBus(const PawnBus &) = delete;
    PawnBus &operator=(const PawnBus &) = delete;

    void write(uint8_t addr, uint8_t cmd, std::span<const uint8_t> data) override {
        if (data.empty() || data.size() > 2) throw Error("unsupported SMBus write");
        ULONG64 value = data[0];
        if (data.size() == 2) value |= static_cast<ULONG64>(data[1]) << 8;          // a word goes low byte first
        if (xfer(addr, kWrite, cmd, data.size() == 2 ? kWordData : kByteData, value, nullptr)) throw Error("SMBus write failed");
    }

    uint8_t read(uint8_t addr, uint8_t cmd) override {
        ULONG64 out = 0;
        if (xfer(addr, kRead, cmd, kByteData, 0, &out)) throw Error("SMBus read failed");
        return static_cast<uint8_t>(out);
    }

    bool present(uint8_t addr) override {
        ULONG64 out = 0;
        return xfer(addr, kRead, 0, kByte, 0, &out) == 0;
    }

private:
    void init() {
        wchar_t dir[MAX_PATH]{};
        ExpandEnvironmentStringsW(L"%ProgramFiles%\\PawnIO\\PawnIOLib.dll", dir, MAX_PATH);
        m_lib = LoadLibraryW(dir);
        if (!m_lib) throw Error("PawnIO is not installed");
        const auto open = reinterpret_cast<PawnOpen>(GetProcAddress(m_lib, "pawnio_open"));
        const auto load = reinterpret_cast<PawnLoad>(GetProcAddress(m_lib, "pawnio_load"));
        m_execute = reinterpret_cast<PawnExecute>(GetProcAddress(m_lib, "pawnio_execute"));
        m_close = reinterpret_cast<PawnClose>(GetProcAddress(m_lib, "pawnio_close"));
        if (!open || !load || !m_execute || !m_close) throw Error("PawnIO's library is not the expected one");
        const auto module = readFile(besideProgram(L"SmbusPIIX4.bin"));
        if (module.empty()) throw Error("SmbusPIIX4.bin is missing next to the program");
        if (open(&m_handle) != S_OK) {
            m_handle = nullptr;
            throw Error("PawnIO did not open (it needs Administrator)");
        }
        if (load(m_handle, module.data(), module.size()) != S_OK) throw Error("PawnIO refused the SMBus module");
        // the same lock OpenRGB and the hardware monitors take around every transfer
        m_mutex = CreateMutexW(nullptr, FALSE, L"Global\\Access_SMBUS.HTP.Method");
        std::array<ULONG64, 1> port{0};
        std::array<ULONG64, 1> out{};
        if (call("ioctl_piix4_port_sel", port.data(), port.size(), out.data(), out.size())) throw Error("cannot select the memory's SMBus port");
        std::array<ULONG64, 1> in{0};
        std::array<ULONG64, 3> id{};
        if (call("ioctl_identity", in.data(), in.size(), id.data(), id.size())) throw Error("the SMBus module did not say what it is");
        char name[9]{};
        std::memcpy(name, &id[0], 8);
        if (std::strcmp(name, "PIIX4") != 0) throw Error("not an AMD SMBus");
    }

    void release() {
        if (m_mutex) CloseHandle(m_mutex);
        if (m_handle) m_close(m_handle);
        if (m_lib) FreeLibrary(m_lib);
        m_mutex = m_handle = nullptr;
        m_lib = nullptr;
    }

    HRESULT call(PCSTR name, const ULONG64 *in, size_t inSize, ULONG64 *out, size_t outSize) {
        if (m_mutex) WaitForSingleObject(m_mutex, 2000);
        SIZE_T returned = 0;
        const HRESULT st = m_execute(m_handle, name, in, inSize, out, outSize, &returned);
        if (m_mutex) ReleaseMutex(m_mutex);
        return st;
    }

    // in: address, direction, command, size, then the 34-byte i2c_smbus_data union in five words
    HRESULT xfer(uint8_t addr, ULONG64 rw, uint8_t cmd, ULONG64 size, ULONG64 data, ULONG64 *out) {
        std::array<ULONG64, 9> in{addr, rw, cmd, size, data};
        std::array<ULONG64, 5> result{};
        const HRESULT st = call("ioctl_smbus_xfer", in.data(), in.size(), result.data(), result.size());
        if (out) *out = result[0];
        return st;
    }

    HMODULE m_lib = nullptr;
    HANDLE m_handle = nullptr;
    HANDLE m_mutex = nullptr;
    PawnExecute m_execute = nullptr;
    PawnClose m_close = nullptr;
};

}  // namespace

std::unique_ptr<Bus> asusGpu() {
    const HMODULE nv = LoadLibraryW(L"nvapi64.dll");          // kept loaded: NvAPI does not like to be unloaded
    if (!nv) return nullptr;
    const auto query = reinterpret_cast<QueryInterface>(GetProcAddress(nv, "nvapi_QueryInterface"));
    if (!query) return nullptr;
    const auto init = reinterpret_cast<NvInitialize>(query(kNvInitialize));
    const auto enumGpus = reinterpret_cast<NvEnumGpus>(query(kNvEnumGpus));
    const auto pciIds = reinterpret_cast<NvPciIds>(query(kNvPciIds));
    const auto write = reinterpret_cast<NvI2c>(query(kNvI2cWrite));
    const auto read = reinterpret_cast<NvI2c>(query(kNvI2cRead));
    if (!init || !enumGpus || !pciIds || !write || !read) throw Error("this NVIDIA driver has no I2C access");
    if (init() != 0) throw Error("NvAPI did not start");
    std::array<void *, 64> gpus{};
    int32_t count = 0;
    if (enumGpus(gpus.data(), &count) != 0) return nullptr;
    for (int32_t i = 0; i < count && i < 64; i++) {
        uint32_t device = 0, subsystem = 0, revision = 0, ext = 0;
        if (pciIds(gpus[static_cast<size_t>(i)], &device, &subsystem, &revision, &ext) != 0) continue;
        if ((device & 0xFFFF) == kNvidia && (subsystem & 0xFFFF) == kAsus) return std::make_unique<NvBus>(gpus[static_cast<size_t>(i)], write, read);
    }
    return nullptr;
}

std::unique_ptr<Bus> dimms() { return std::make_unique<PawnBus>(); }

}  // namespace smbus
