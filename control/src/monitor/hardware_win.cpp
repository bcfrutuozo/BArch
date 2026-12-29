// The inventory on Windows: the firmware's own tables (SMBIOS), the registry, and what each device says to the system. No administrator.
#include "../deep/client.h"
#include "part.h"
#include "process_win.h"
#include "sys.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QRegularExpression>
#include <QSettings>
#include <QTimeZone>
#include <QMap>

#include <winsock2.h>
#include <ws2ipdef.h>
#include <iphlpapi.h>
#include <netioapi.h>
#include <cfgmgr32.h>
#include <setupapi.h>
#include <winioctl.h>
#include <nvme.h>
#include <usbioctl.h>
#define INITGUID
#include <initguid.h>
#include <devguid.h>
#include <devpkey.h>

#include <algorithm>
#include <cmath>
#include <intrin.h>
#include <vector>

namespace monitor {

namespace {
// of pciprop.h, which only declares them once another header came first
constexpr DEVPROPKEY pcie(ULONG id) { return {{0x3ab22e31, 0x8264, 0x4b4e, {0x9a, 0xf5, 0xa8, 0xd2, 0xd8, 0xe3, 0x3e, 0x62}}, id}; }
constexpr GUID kHub = {0xf18a0e88, 0xc30c, 0x11d0, {0x88, 0x15, 0x00, 0xa0, 0xc9, 0x06, 0xbe, 0xd8}};          // usbiodef.h's
constexpr DEVPROPKEY kSpeed = pcie(9), kWidth = pcie(10), kMaxSpeed = pcie(11), kMaxWidth = pcie(12);

struct Device { DEVINST at = 0; int bus = -1, place = -1; QString id, name, maker, driver, version, kind, where; Pci pci; };          // place: device << 3 | function

QVariant property(HDEVINFO set, SP_DEVINFO_DATA *d, const DEVPROPKEY &key) {
    DEVPROPTYPE type = 0;
    DWORD size = 0;
    SetupDiGetDevicePropertyW(set, d, &key, &type, nullptr, 0, &size, 0);
    if (!size) return {};
    std::vector<BYTE> b(size + 2);
    if (!SetupDiGetDevicePropertyW(set, d, &key, &type, b.data(), size, &size, 0)) return {};
    if (type == DEVPROP_TYPE_STRING) return QString::fromWCharArray(reinterpret_cast<const wchar_t *>(b.data()));
    if (type == DEVPROP_TYPE_UINT32) return *reinterpret_cast<const UINT32 *>(b.data());
    if (type == DEVPROP_TYPE_FILETIME) { const auto *t = reinterpret_cast<const FILETIME *>(b.data()); return QDateTime::fromSecsSinceEpoch(qint64((quint64(t->dwHighDateTime) << 32 | t->dwLowDateTime) / 10000000) - 11644473600, QTimeZone::UTC).toString("yyyy-MM-dd"); }
    return {};
}
QList<Device> devices(const wchar_t *enumerator, const GUID *kind = nullptr) {
    QList<Device> out;
    const HDEVINFO set = SetupDiGetClassDevsW(kind, enumerator, nullptr, DIGCF_PRESENT | (kind ? 0 : DIGCF_ALLCLASSES));
    if (set == INVALID_HANDLE_VALUE) return out;
    SP_DEVINFO_DATA d{};
    d.cbSize = sizeof d;
    for (DWORD i = 0; SetupDiEnumDeviceInfo(set, i, &d); ++i) {
        const auto text = [&](const DEVPROPKEY &k) { return property(set, &d, k).toString().trimmed(); };
        Device x;
        x.at = d.DevInst;
        x.id = text(DEVPKEY_Device_InstanceId);
        x.name = text(DEVPKEY_Device_BusReportedDeviceDesc);
        const QString friendly = text(DEVPKEY_Device_FriendlyName), described = text(DEVPKEY_Device_DeviceDesc);
        if (x.name.isEmpty() || !x.id.startsWith("USB\\")) x.name = friendly.isEmpty() ? described : friendly;
        x.maker = text(DEVPKEY_Device_Manufacturer);
        x.driver = text(DEVPKEY_Device_Service);
        x.kind = text(DEVPKEY_Device_Class);
        x.where = text(DEVPKEY_Device_LocationInfo);
        x.version = text(DEVPKEY_Device_DriverVersion);
        if (const QString when = text(DEVPKEY_Device_DriverDate); !x.version.isEmpty() && !when.isEmpty()) x.version += " of " + when;
        // 1 to 6: 2.5, 5, 8, 16, 32 and 64 GT/s
        const auto link = [&](const DEVPROPKEY &speed, const DEVPROPKEY &width) {
            static const char *const rates[] = {"", "2.5", "5.0", "8.0", "16.0", "32.0", "64.0"};
            const uint s = property(set, &d, speed).toUInt();
            return s >= 1 && s <= 6 ? pcieSaid(rates[s], QString::number(property(set, &d, width).toUInt())) : QString();
        };
        if (x.id.startsWith("PCI\\")) {
            const uint place = property(set, &d, DEVPKEY_Device_Address).toUInt();
            x.bus = property(set, &d, DEVPKEY_Device_BusNumber).toInt();
            x.place = int((place >> 16) << 3 | (place & 7));
            static const QRegularExpression rx("VEN_(\\w{4})&DEV_(\\w{4})&SUBSYS_(\\w{4})(\\w{4})&REV_(\\w{2})");
            const auto n = rx.match(x.id);
            const QString by = assembler(n.captured(4).toInt(nullptr, 16));
            x.pci = {x.id, x.kind, x.maker.startsWith('(') ? QString() : x.maker, x.name, x.driver, link(kSpeed, kWidth), link(kMaxSpeed, kMaxWidth), n.hasMatch() ? QString("%1:%2 revision %3").arg(n.captured(1), n.captured(2), n.captured(5)).toLower() + (by.isEmpty() ? "" : ", assembled by " + by) : QString()};
            // what is inside the processor or the chipset is on no real lanes: what it says of them means nothing
            if (x.id.startsWith("PCI\\VEN_1022") || x.id.startsWith("PCI\\VEN_1002")) x.pci.now.clear();
        }
        out << x;
    }
    SetupDiDestroyDeviceInfoList(set);
    return out;
}
QVariant registry(const QString &key, const QString &value) { return QSettings("HKEY_LOCAL_MACHINE\\" + key, QSettings::NativeFormat).value(value); }

QByteArray bytes(const QString &key, const wchar_t *value) {          // QSettings reads these as text
    DWORD size = 0;
    if (RegGetValueW(HKEY_LOCAL_MACHINE, windows::wide(key), value, RRF_RT_REG_BINARY, nullptr, nullptr, &size) != ERROR_SUCCESS) return {};
    QByteArray b(qsizetype(size), 0);
    return RegGetValueW(HKEY_LOCAL_MACHINE, windows::wide(key), value, RRF_RT_REG_BINARY, nullptr, b.data(), &size) == ERROR_SUCCESS ? b : QByteArray();
}

QString at(const Device &d) { return QString("%1:%2.%3").arg(d.bus, 2, 16, QChar('0')).arg(d.place >> 3, 2, 16, QChar('0')).arg(d.place & 7); }          // as lspci writes it

struct Plugged { QString id, speed; int version = 0; };          // by "VID_1234&PID_5678": what the hub says of what is in its ports
QList<Plugged> plugged() {
    QList<Plugged> out;
    const HDEVINFO set = SetupDiGetClassDevsW(&kHub, nullptr, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    SP_DEVICE_INTERFACE_DATA face{};
    face.cbSize = sizeof face;
    for (DWORD i = 0; set != INVALID_HANDLE_VALUE && SetupDiEnumDeviceInterfaces(set, nullptr, &kHub, i, &face); ++i) {
        DWORD size = 0, got = 0;
        SetupDiGetDeviceInterfaceDetailW(set, &face, nullptr, 0, &size, nullptr);
        std::vector<BYTE> b(size + 8);
        auto *detail = reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W *>(b.data());
        detail->cbSize = sizeof *detail;
        if (!SetupDiGetDeviceInterfaceDetailW(set, &face, detail, size, nullptr, nullptr)) continue;
        const HANDLE h = CreateFileW(detail->DevicePath, GENERIC_WRITE, FILE_SHARE_WRITE | FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);          // to be asked, as every reader of the ports does
        if (h == INVALID_HANDLE_VALUE) continue;
        USB_NODE_INFORMATION node{};
        if (DeviceIoControl(h, IOCTL_USB_GET_NODE_INFORMATION, &node, sizeof node, &node, sizeof node, &got, nullptr)) for (ULONG port = 1; port <= node.u.HubInformation.HubDescriptor.bNumberOfPorts; ++port) {
            std::vector<BYTE> c(sizeof(USB_NODE_CONNECTION_INFORMATION_EX) + 30 * sizeof(USB_PIPE_INFO));
            auto *x = reinterpret_cast<USB_NODE_CONNECTION_INFORMATION_EX *>(c.data());
            x->ConnectionIndex = port;
            if (!DeviceIoControl(h, IOCTL_USB_GET_NODE_CONNECTION_INFORMATION_EX, x, DWORD(c.size()), x, DWORD(c.size()), &got, nullptr) || x->ConnectionStatus != DeviceConnected) continue;
            USB_NODE_CONNECTION_INFORMATION_EX_V2 v{};
            v.ConnectionIndex = port;
            v.Length = sizeof v;
            v.SupportedUsbProtocols.Usb300 = 1;
            const bool two = DeviceIoControl(h, IOCTL_USB_GET_NODE_CONNECTION_INFORMATION_EX_V2, &v, sizeof v, &v, sizeof v, &got, nullptr);
            const QString speed = two && v.Flags.DeviceIsOperatingAtSuperSpeedPlusOrHigher ? "10 Gb/s or more" : (two && v.Flags.DeviceIsOperatingAtSuperSpeedOrHigher) || x->Speed == 3 ? "5 Gb/s" : x->Speed == 2 ? "480 Mb/s" : x->Speed == 1 ? "12 Mb/s" : "1.5 Mb/s";
            out << Plugged{QString("VID_%1&PID_%2").arg(x->DeviceDescriptor.idVendor, 4, 16, QChar('0')).arg(x->DeviceDescriptor.idProduct, 4, 16, QChar('0')).toUpper(), speed, int(x->DeviceDescriptor.bcdUSB)};
        }
        CloseHandle(h);
    }
    if (set != INVALID_HANDLE_VALUE) SetupDiDestroyDeviceInfoList(set);
    return out;
}

struct Shown { QString path, at, now; };          // the screens in use: the way to their registry key, and what they are doing
QList<Shown> shown() {
    QList<Shown> out;
    UINT32 np = 0, nm = 0;
    if (GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &np, &nm) != ERROR_SUCCESS) return out;
    std::vector<DISPLAYCONFIG_PATH_INFO> paths(np);
    std::vector<DISPLAYCONFIG_MODE_INFO> modes(nm);
    if (QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &np, paths.data(), &nm, modes.data(), nullptr) != ERROR_SUCCESS) return out;
    for (UINT32 i = 0; i < np; ++i) {
        const auto &t = paths[i].targetInfo;
        DISPLAYCONFIG_TARGET_DEVICE_NAME name{};
        name.header = {DISPLAYCONFIG_DEVICE_INFO_GET_TARGET_NAME, sizeof name, t.adapterId, t.id};
        if (DisplayConfigGetDeviceInfo(&name.header) != ERROR_SUCCESS) continue;
        DISPLAYCONFIG_GET_ADVANCED_COLOR_INFO color{};
        color.header = {DISPLAYCONFIG_DEVICE_INFO_GET_ADVANCED_COLOR_INFO, sizeof color, t.adapterId, t.id};
        const bool hdr = DisplayConfigGetDeviceInfo(&color.header) == ERROR_SUCCESS && color.advancedColorEnabled;
        Shown s;
        s.path = QString::fromWCharArray(name.monitorDevicePath).section('#', 1, 2).replace('#', '\\');
        switch (name.outputTechnology) {
        case DISPLAYCONFIG_OUTPUT_TECHNOLOGY_HDMI: s.at = "HDMI"; break;
        case DISPLAYCONFIG_OUTPUT_TECHNOLOGY_DISPLAYPORT_EXTERNAL: case DISPLAYCONFIG_OUTPUT_TECHNOLOGY_DISPLAYPORT_USB_TUNNEL: s.at = "DisplayPort"; break;
        case DISPLAYCONFIG_OUTPUT_TECHNOLOGY_DVI: s.at = "DVI"; break;
        case DISPLAYCONFIG_OUTPUT_TECHNOLOGY_INTERNAL: case DISPLAYCONFIG_OUTPUT_TECHNOLOGY_DISPLAYPORT_EMBEDDED: s.at = "Inside the machine"; break;
        default: break;
        }
        if (const UINT32 m = paths[i].sourceInfo.modeInfoIdx; m < nm && t.refreshRate.Denominator)
            s.now = QString("%1 x %2 at %3 Hz, %4").arg(modes[m].sourceMode.width).arg(modes[m].sourceMode.height).arg(double(t.refreshRate.Numerator) / t.refreshRate.Denominator, 0, 'f', 0).arg(hdr ? "HDR" : "SDR");
        out << s;
    }
    return out;
}
}  // namespace

QVariantList inventory() {
    QList<Part> out;
    std::vector<BYTE> table(GetSystemFirmwareTable('RSMB', 0, nullptr, 0));
    GetSystemFirmwareTable('RSMB', 0, table.data(), DWORD(table.size()));
    const Firmware f = parseSmbios(QByteArray(reinterpret_cast<const char *>(table.data()), qsizetype(table.size())).mid(8));          // its own head first
    const QList<Device> cards = devices(L"PCI");

    // ---- the system
    {
        const QString at = "SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion", build = registry(at, "CurrentBuildNumber").toString();
        // the registry still says Windows 10 of what is 11
        const QString name = registry(at, "ProductName").toString().replace("Windows 10", build.toInt() >= 22000 ? "Windows 11" : "Windows 10");
        Part p("System", 0xF05B3, name);
        p.pictured("Microsoft", "Microsoft Windows", "system");
        p.row("Edition", name).row("Version", registry(at, "DisplayVersion").toString()).row("Build", build + "." + registry(at, "UBR").toString());
        if (const qint64 when = registry(at, "InstallDate").toLongLong()) p.row("Installed on", QDateTime::fromSecsSinceEpoch(when).toString("yyyy-MM-dd"));
        FIRMWARE_TYPE type{};
        if (GetFirmwareType(&type)) p.row("Starts by", type == FirmwareTypeUefi ? "UEFI" : "BIOS");
        if (const QVariant v = registry("SYSTEM\\CurrentControlSet\\Control\\SecureBoot\\State", "UEFISecureBootEnabled"); v.isValid()) p.row("Secure Boot", v.toInt() ? "On" : "Off");
        for (const Device &d : devices(nullptr)) if (d.kind == "SecurityDevices" && d.name.contains("Trusted Platform")) p.row("TPM", d.name.section(' ', -1));
        struct { ULONG size, options; } integrity{8, 0};          // what the kernel does now: the registry only has what was asked of it
        if (const auto query = reinterpret_cast<LONG(WINAPI *)(ULONG, void *, ULONG, ULONG *)>(reinterpret_cast<void *>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtQuerySystemInformation"))); query && query(103, &integrity, sizeof integrity, nullptr) >= 0) p.row("Memory integrity", integrity.options & 0x400 ? "On" : "Off");
        out << p;
    }
    // ---- the processor
    {
        const QString at = "HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", full = registry(at, "ProcessorNameString").toString().trimmed();
        Part p("Processor", 0xF061A, QString(full).remove(QRegularExpression(" \\d+-Core Processor|\\(R\\)|\\(TM\\)")));
        DWORD size = 0;
        GetLogicalProcessorInformationEx(RelationAll, nullptr, &size);
        std::vector<BYTE> b(size);
        int cores = 0, threads = 0;
        QList<QPair<double, KAFFINITY>> thirds;
        if (GetLogicalProcessorInformationEx(RelationAll, reinterpret_cast<SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX *>(b.data()), &size)) for (DWORD i = 0; i < size;) {
            const auto *x = reinterpret_cast<const SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX *>(b.data() + i);
            i += x->Size;
            if (x->Relationship == RelationProcessorCore) { ++cores; threads += int(__popcnt64(x->Processor.GroupMask[0].Mask)); }
            if (x->Relationship != RelationCache) continue;
            const double kb = double(x->Cache.CacheSize) / 1024;
            if (x->Cache.Level == 3) thirds << qMakePair(kb / 1024, x->Cache.GroupMask.Mask);
        }
        p.row("Name", full).row("Cores and threads", QString("%1 cores, %2 threads").arg(cores).arg(threads));
        p.row("Socket", f.socket);
        if (const QByteArray v = bytes(at, L"Update Revision"); v.size() >= 4) {          // the revision is in the half that is not empty
            quint32 r = 0;
            for (qsizetype i = 0; i + 4 <= v.size() && !r; i += 4) memcpy(&r, v.constData() + i, 4);
            if (r) p.row("Microcode", "0x" + QString::number(r, 16));
        }
        for (int i = 0; i < thirds.size(); ++i) {
            QStringList l;          // 0-7 and 16-23
            for (int t = 0; t < 64; ++t) if (thirds[i].second >> t & 1) { int last = t; while (last < 63 && thirds[i].second >> (last + 1) & 1) ++last; l << QString("%1-%2").arg(t).arg(last); t = last; }
            p.row(thirds.size() > 1 ? QString("Chiplet %1").arg(i + 1) : "Third cache", QString("%1 MB of L3%2, threads %3").arg(thirds[i].first).arg(thirds[i].first >= 90 ? " (3D V-Cache)" : "", l.join(" and ")));
        }
        p.row("Clock it is sold at", QString("%1 MHz").arg(registry(at, "~MHz").toInt()) + (f.fastest ? QString(", up to %1 MHz").arg(f.fastest) : "") + (f.clock ? QString(", from a base of %1 MHz").arg(f.clock) : ""));
        ULONG need = 0;
        GetSystemCpuSetInformation(nullptr, 0, &need, GetCurrentProcess(), 0);
        std::vector<BYTE> sets(need);
        QList<QPair<int, int>> rank;          // what the firmware told Windows of each core: the higher, the faster
        if (need && GetSystemCpuSetInformation(reinterpret_cast<SYSTEM_CPU_SET_INFORMATION *>(sets.data()), need, &need, GetCurrentProcess(), 0)) for (ULONG i = 0; i < need;) {
            const auto *x = reinterpret_cast<const SYSTEM_CPU_SET_INFORMATION *>(sets.data() + i);
            i += x->Size;
            if (x->Type == CpuSetInformation && x->CpuSet.LogicalProcessorIndex == x->CpuSet.CoreIndex) rank << qMakePair(-int(x->CpuSet.SchedulingClass), int(x->CpuSet.CoreIndex) * cores / std::max(threads, 1));
        }
        std::stable_sort(rank.begin(), rank.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
        QStringList best;
        for (const auto &r : std::as_const(rank)) best << QString::number(r.second);
        if (!rank.isEmpty() && rank.constFirst().first != rank.constLast().first) p.row("Its best cores, in order", best.join(", "));
        chip(&p);
        out << p;
    }
    // ---- memory
    {
        Part p = memory(f.modules, f.memory);
        const auto deeper = deep::memory();
        if (const deep::Timings t = deeper ? deep::timings(deeper->umc) : deep::Timings{}; t.cl) {
            p.row("Timings now", QString("%1-%2-%3-%4, tRC %5, %6").arg(t.cl).arg(t.rcd).arg(t.rp).arg(t.ras).arg(t.rc).arg(t.two ? "2T" : "1T") + (t.gear ? ", Gear Down Mode" : ""));
            p.row("The finer ones", QString("tRCDWR %1, tCWL %2, tRRD %3/%4, tFAW %5, tWTR %6/%7, tWR %8, tRTP %9").arg(t.rcdWrite).arg(t.cwl).arg(t.rrdS).arg(t.rrdL).arg(t.faw).arg(t.wtrS).arg(t.wtrL).arg(t.wr).arg(t.rtp) + QString(", tRDWR %1, tWRRD %2").arg(t.rdwr).arg(t.wrrd));
            p.row("Refresh", QString("every %1 turns (%2 µs), taking %3 (%4 ns)").arg(t.refi).arg(double(t.refi) / t.mhz, 0, 'f', 1).arg(t.rfc).arg(t.rfc * 1000.0 / t.mhz, 0, 'f', 0));
            p.row("First word after", QString("%1 ns").arg(t.cl * 1000.0 / t.mhz, 0, 'f', 1));
        } else if (!deeper) p.row("Timings and sticks", "Not read", "They need barch-lightsd running as Administrator (the BArch Lights task)");
        MEMORYSTATUSEX mem{};
        mem.dwLength = sizeof mem;
        if (GlobalMemoryStatusEx(&mem)) p.row("Left for the system", QString::number(double(mem.ullTotalPhys) / 1073741824.0, 'f', 1) + " GB");
        QStringList files;
        for (const QString &s : registry("SYSTEM\\CurrentControlSet\\Control\\Session Manager\\Memory Management", "ExistingPageFiles").toStringList()) files << QString(s).remove("\\??\\");
        p.row("Swap", files.join("; "));
        QMap<int, QByteArray> spd;
        for (int i = 0; deeper && i < deep::kSticks; ++i) if (deeper->there >> i & 1) spd[i] = QByteArray(reinterpret_cast<const char *>(deeper->spd[i]), deep::kSpd);
        sticks(&p, f.modules, spd);
        out << p;
    }
    // ---- the board
    {
        Part p("Board", 0xF0697, f.board);
        const auto real = [](const QString &s) { return s.contains("filled by", Qt::CaseInsensitive) || s.contains("default string", Qt::CaseInsensitive) ? QString() : s; };
        p.row("Maker", f.maker).row("Model", f.board).row("Revision", real(f.version)).row("Product", real(f.product)).row("BIOS", f.bios + " of " + f.date.section('/', 2, 2) + "-" + f.date.section('/', 0, 0) + "-" + f.date.section('/', 1, 1));
        p.row("BIOS made by", f.biosMaker + (f.major || f.minor ? QString(", core %1.%2").arg(f.major).arg(f.minor) : "") + (f.romKb ? QString(", a chip of %1 MB").arg(f.romKb / 1024.0) : ""));
        p.row("SMBIOS", QString("%1.%2").arg(table.size() > 2 ? table[1] : 0).arg(table.size() > 2 ? table[2] : 0));
        p.row("Sound chip", f.sound);
        QStringList plugs = f.plugs, kinds = f.plugs;
        kinds.removeDuplicates();
        for (QString &k : kinds) if (const auto n = plugs.count(k); n > 1) k = QString("%1 %2").arg(n).arg(k);
        p.row("Plugs on it", kinds.join(", "));
        if (!f.places.isEmpty()) p.head("Slots");
        for (const Firmware::Slot &s : f.places) {
            QString in;          // what hangs from the port the slot is
            for (const Device &port : cards) if (port.bus == s.bus && port.place == s.place) for (const Device &c : cards) if (DEVINST up = 0; CM_Get_Parent(&up, c.at, 0) == CR_SUCCESS && up == port.at && (c.place & 7) == 0) in = c.driver.compare("pci", Qt::CaseInsensitive) == 0 ? QString("it goes through the chipset, which does not tell") : c.name + (c.pci.now.isEmpty() ? "" : ", " + c.pci.now);
            p.row(s.name, (s.kind + (s.lanes ? QString(" x%1").arg(s.lanes) : "") + ": " + (in.isEmpty() ? "nothing seen in it" : in)));
        }
        out << p;
    }
    // ---- the graphics card
    if (!nvidia(&out)) for (const Device &c : cards) if (c.kind == "Display") out << Part("Graphics card", 0xF08AE, c.name).row("Name", c.name).row("Driver", c.driver).row("Link", c.pci.now);
    // ---- the screens
    {
        Part p("Screens", 0xF0379);
        QStringList names;
        for (const Shown &x : shown()) {
            Screen s;
            if (parseEdid(bytes("SYSTEM\\CurrentControlSet\\Enum\\DISPLAY\\" + x.path + "\\Device Parameters", L"EDID"), &s)) names << screen(&p, s, x.at, x.now);
        }
        p.at["about"] = names.join(", ");
        out << p;
    }
    // ---- disks
    {
        Part p("Disks", 0xF02CA);
        int n = 0;
        QHash<int, QStringList> letters;
        for (const QFileInfo &d : QDir::drives()) {
            const HANDLE h = CreateFileW(windows::wide("\\\\.\\" + d.path().left(2)), 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
            STORAGE_DEVICE_NUMBER at{};
            DWORD got = 0;
            if (h == INVALID_HANDLE_VALUE) continue;
            if (DeviceIoControl(h, IOCTL_STORAGE_GET_DEVICE_NUMBER, nullptr, 0, &at, sizeof at, &got, nullptr) && at.DeviceType == FILE_DEVICE_DISK) letters[int(at.DeviceNumber)] << d.path().left(2);
            CloseHandle(h);
        }
        const HDEVINFO set = SetupDiGetClassDevsW(&GUID_DEVINTERFACE_DISK, nullptr, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
        QMap<int, Part> found;
        SP_DEVICE_INTERFACE_DATA face{};
        face.cbSize = sizeof face;
        for (DWORD i = 0; set != INVALID_HANDLE_VALUE && SetupDiEnumDeviceInterfaces(set, nullptr, &GUID_DEVINTERFACE_DISK, i, &face); ++i) {
            DWORD size = 0, got = 0;
            SetupDiGetDeviceInterfaceDetailW(set, &face, nullptr, 0, &size, nullptr);
            std::vector<BYTE> b(size + 8);
            auto *detail = reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W *>(b.data());
            detail->cbSize = sizeof *detail;
            SP_DEVINFO_DATA d{};
            d.cbSize = sizeof d;
            if (!SetupDiGetDeviceInterfaceDetailW(set, &face, detail, size, nullptr, &d)) continue;
            const HANDLE h = CreateFileW(detail->DevicePath, 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
            if (h == INVALID_HANDLE_VALUE) continue;
            STORAGE_DEVICE_NUMBER at{};
            DISK_GEOMETRY_EX shape{};
            std::vector<BYTE> r(2048);
            const auto ask = [&](STORAGE_PROPERTY_ID id) { STORAGE_PROPERTY_QUERY q{id, PropertyStandardQuery, {}}; std::fill(r.begin(), r.end(), BYTE(0)); return DeviceIoControl(h, IOCTL_STORAGE_QUERY_PROPERTY, &q, sizeof q, r.data(), DWORD(r.size()), &got, nullptr) != FALSE; };
            const bool numbered = DeviceIoControl(h, IOCTL_STORAGE_GET_DEVICE_NUMBER, nullptr, 0, &at, sizeof at, &got, nullptr);
            if (numbered && DeviceIoControl(h, IOCTL_DISK_GET_DRIVE_GEOMETRY_EX, nullptr, 0, &shape, sizeof shape, &got, nullptr) && shape.DiskSize.QuadPart > 0 && ask(StorageDeviceProperty)) {
                const auto *x = reinterpret_cast<const STORAGE_DEVICE_DESCRIPTOR *>(r.data());
                const auto text = [&](DWORD o) { return o && o < got ? QString::fromLatin1(reinterpret_cast<const char *>(r.data()) + o).trimmed() : QString(); };
                const bool usb = x->BusType == BusTypeUsb, nvme = x->BusType == BusTypeNvme;
                const int number = int(at.DeviceNumber);
                Part one("", 0);
                one.head(usb ? (text(x->VendorIdOffset) + ' ' + text(x->ProductIdOffset)).simplified() : text(x->ProductIdOffset));
                one.row("Is", QString("disk %1, ").arg(number) + kit::Sys::size(double(shape.DiskSize.QuadPart))).row("Letters", letters[number].join(", ")).row("Firmware", text(x->ProductRevisionOffset));
                if (DEVINST up = 0; nvme && CM_Get_Parent(&up, d.DevInst, 0) == CR_SUCCESS) for (const Device &c : cards) if (c.at == up) one.row("Link", c.pci.now + (c.pci.now == c.pci.best ? "" : ", up to " + c.pci.best), slow(c.pci));
                if (usb) one.row("Link", "USB");
                if (nvme) {
                    const auto tell = [&](STORAGE_PROTOCOL_NVME_DATA_TYPE kind, DWORD what, DWORD length) {
                        constexpr DWORD head = offsetof(STORAGE_PROPERTY_QUERY, AdditionalParameters) + sizeof(STORAGE_PROTOCOL_SPECIFIC_DATA);
                        std::vector<BYTE> m(head + length);
                        auto *q = reinterpret_cast<STORAGE_PROPERTY_QUERY *>(m.data());
                        q->PropertyId = StorageAdapterProtocolSpecificProperty;
                        q->QueryType = PropertyStandardQuery;
                        auto *a = reinterpret_cast<STORAGE_PROTOCOL_SPECIFIC_DATA *>(q->AdditionalParameters);
                        *a = {};
                        a->ProtocolType = ProtocolTypeNvme;
                        a->DataType = DWORD(kind);
                        a->ProtocolDataRequestValue = what;
                        a->ProtocolDataOffset = sizeof *a;
                        a->ProtocolDataLength = length;
                        return DeviceIoControl(h, IOCTL_STORAGE_QUERY_PROPERTY, m.data(), DWORD(m.size()), m.data(), DWORD(m.size()), &got, nullptr) ? QByteArray(reinterpret_cast<const char *>(m.data()) + head, length) : QByteArray();
                    };
                    if (Health now; parseSmart(tell(NVMeDataTypeLogPage, 2, 512), &now)) health(&one, now);
                    controller(&one, tell(NVMeDataTypeIdentify, NVME_IDENTIFY_CNS_CONTROLLER, 4096));
                }
                if (ask(StorageAccessAlignmentProperty)) { const auto *a = reinterpret_cast<const STORAGE_ACCESS_ALIGNMENT_DESCRIPTOR *>(r.data()); one.row("Blocks", QString("%1 bytes, %2 inside").arg(a->BytesPerLogicalSector).arg(a->BytesPerPhysicalSector)); }
                if (ask(StorageDeviceTrimProperty)) one.row("Trims", reinterpret_cast<const DEVICE_TRIM_DESCRIPTOR *>(r.data())->TrimEnabled ? "Yes" : "No");
                found.insert(number, one);
            }
            CloseHandle(h);
        }
        if (set != INVALID_HANDLE_VALUE) SetupDiDestroyDeviceInfoList(set);
        for (const Part &o : std::as_const(found)) { p.rows += o.rows; ++n; }
        p.at["about"] = QString("%1 disks").arg(n);
        out << p;
    }
    // ---- network
    {
        Part p("Network", 0xF0317);
        QStringList up;
        MIB_IF_TABLE2 *t = nullptr;
        if (GetIfTable2(&t) == NO_ERROR) {
            for (ULONG i = 0; i < t->NumEntries; ++i) {
                const MIB_IF_ROW2 &r = t->Table[i];
                if (!r.InterfaceAndOperStatusFlags.HardwareInterface || r.InterfaceAndOperStatusFlags.FilterInterface || !r.Mtu) continue;          // with no size: only a face of another
                const QString alias = QString::fromWCharArray(r.Alias), name = QString::fromWCharArray(r.Description);
                const bool on = r.OperStatus == IfOperStatusUp && r.MediaConnectState == MediaConnectStateConnected;
                const double s = double(r.ReceiveLinkSpeed) / 1e6;
                p.head(name).row("Is", alias + (on ? "" : ", with nothing plugged in"));
                for (const Device &c : cards) if (c.name == name) p.row("Driver", c.driver + (c.version.isEmpty() ? "" : " " + c.version)).row("PCI", c.pci.ids + ", at " + monitor::at(c));
                if (on && s > 0) { p.row("Speed", s >= 1000 ? QString::number(s / 1000) + " Gb/s" : QString::number(s) + " Mb/s"); up << alias; }
                for (const Device &c : cards) if (c.name == name) p.row("Link", c.pci.now, slow(c.pci));
                p.row("Packets up to", QString::number(r.Mtu) + " bytes");
                if (on) p.row("Since it came up", kit::Sys::size(double(r.InOctets)) + " received, " + kit::Sys::size(double(r.OutOctets)) + " sent").row("Errors", r.InErrors + r.OutErrors ? QString("%1 received, %2 sent").arg(r.InErrors).arg(r.OutErrors) : "None");
            }
            FreeMibTable(t);
        }
        p.at["about"] = up.join(", ");
        out << p;
    }
    // ---- sound
    {
        Part p("Sound", 0xF057E);
        int n = 0;
        for (const Device &d : devices(nullptr, &GUID_DEVCLASS_MEDIA)) if (!d.id.startsWith("ROOT\\") && !d.id.startsWith("SW") && !d.id.startsWith("BTHHF")) {
            p.head(d.name).sort(sortOf(d.name + " audio")).row("Connected by", d.id.startsWith("USB\\") ? "USB" : d.id.startsWith("BTH") ? "Bluetooth" : d.id.startsWith("HDAUDIO\\") || d.id.startsWith("PCI\\") ? "PCIe" : d.id.section('\\', 0, 0)).row("Made by", d.maker.startsWith('(') ? QString() : d.maker).row("Driver", d.version.isEmpty() ? QString() : d.driver + " " + d.version);
            ++n;
        }
        if (n) p.at["about"] = QString::number(n) + (n == 1 ? " device" : " devices");
        out << p;
    }
    // ---- what is plugged into USB
    {
        Part p("USB", 0xF0553);
        int n = 0;
        const QList<Plugged> ports = plugged();
        for (const Device &d : devices(L"USB")) {
            if (d.id.contains("&MI_") || d.id.contains("ROOT_HUB") || d.driver.startsWith("USBHUB", Qt::CaseInsensitive)) continue;          // a part of one, or a hub
            const auto at = QRegularExpression("Port_#0*(\\d+)\\.Hub_#0*(\\d+)").match(d.where);
            const QString id = d.id.section('\\', 1, 1).left(17).toUpper();
            p.head(d.name).group(at.hasMatch() ? "Hub " + at.captured(2) : QString()).sort(sortOf(d.name + ' ' + d.kind));
            for (const Plugged &x : ports) if (x.id == id) { p.row("Speed", x.speed).row("Speaks", QString("USB %1.%2").arg(x.version >> 8).arg(x.version >> 4 & 15)); break; }
            p.row("Port", at.hasMatch() ? QString("%1 of hub %2").arg(at.captured(1), at.captured(2)) : QString()).row("ID", QString(id).remove("VID_").replace("&PID_", ":").toLower()).row("Driver", d.driver);
            ++n;
        }
        p.at["about"] = QString("%1 devices").arg(n);
        out << p;
    }
    // ---- everything on PCIe
    {
        Part p("PCIe", 0xF048D);
        int n = 0;
        for (const Device &d : cards) {
            const Pci &c = d.pci;
            if (d.driver.compare("pci", Qt::CaseInsensitive) == 0 || c.driver.isEmpty()) continue;          // bridges, and what nothing drives
            p.head(c.name).sort(sortOf(c.name + ' ' + d.kind)).row("Made by", c.maker.startsWith("Generic") || c.maker.startsWith("Standard") ? QString() : shorter(c.maker)).row("Link", c.now.isEmpty() || c.now == c.best ? c.now : c.now + " of " + c.best, d.kind == "Display" ? "" : slow(c))
                .row("Driver", c.driver + (d.version.isEmpty() ? "" : " " + d.version)).row("At", monitor::at(d)).row("ID", c.ids);
            ++n;
        }
        p.at["about"] = QString("%1 devices").arg(n);
        out << p;
    }
    QVariantList l;
    for (const Part &p : std::as_const(out)) { QVariantMap m = p.at; m["rows"] = p.rows; l << m; }
    return l;
}

}  // namespace monitor
