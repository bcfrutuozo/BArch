#ifdef _WIN32
#include "disk.h"

#include <algorithm>
#include <cstring>
#include <memory>
#include <thread>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winioctl.h>

namespace engine::disk {

static Error last() { return {int(GetLastError()), std::system_category()}; }
static Error code(DWORD e) { return {int(e), std::system_category()}; }

// past 260 letters, and names ending in a dot
static std::wstring whole(const fs::path &p) {
    std::wstring s = p.native();
    std::replace(s.begin(), s.end(), L'/', L'\\');
    if (s.starts_with(L"\\\\?\\") || !p.is_absolute()) return s;
    return s.starts_with(L"\\\\") ? L"\\\\?\\UNC\\" + s.substr(2) : L"\\\\?\\" + s;
}

namespace {
struct Handle {
    HANDLE h;
    explicit Handle(HANDLE x) : h(x) {}
    ~Handle() { if (*this) CloseHandle(h); }
    Handle(const Handle &) = delete;
    Handle &operator=(const Handle &) = delete;
    explicit operator bool() const { return h != INVALID_HANDLE_VALUE && h != nullptr; }
};
}  // namespace

static constexpr DWORD ShareAll = FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE;
static constexpr int64_t Epoch = 116444736000000000;          // 1970 in Windows' count, in steps of 100 ns

static bool gone(DWORD e) { return e == ERROR_FILE_NOT_FOUND || e == ERROR_PATH_NOT_FOUND; }

Info look(const fs::path &p, Error &e) {
    e.clear();
    const std::wstring w = whole(p);
    const DWORD a = GetFileAttributesW(w.c_str());
    if (a == INVALID_FILE_ATTRIBUTES) { if (!gone(GetLastError())) e = last(); return {}; }
    Info i;
    i.kind = a & FILE_ATTRIBUTE_DIRECTORY ? Kind::Dir : Kind::File;
    if (a & FILE_ATTRIBUTE_REPARSE_POINT) {
        // only links are links: OneDrive's files, and those Windows compresses its own way, are plain files with this mark
        WIN32_FIND_DATAW d;
        const HANDLE f = FindFirstFileW(w.c_str(), &d);
        if (f != INVALID_HANDLE_VALUE) {
            FindClose(f);
            if (d.dwReserved0 == IO_REPARSE_TAG_SYMLINK || d.dwReserved0 == IO_REPARSE_TAG_MOUNT_POINT) i.kind = Kind::Link;
        }
    }
    const DWORD flags = FILE_FLAG_BACKUP_SEMANTICS | (i.kind == Kind::Link ? FILE_FLAG_OPEN_REPARSE_POINT : 0);
    const Handle h(CreateFileW(w.c_str(), FILE_READ_ATTRIBUTES, ShareAll, nullptr, OPEN_EXISTING, flags, nullptr));
    BY_HANDLE_FILE_INFORMATION b;
    if (!h || !GetFileInformationByHandle(h.h, &b)) { e = last(); return {}; }
    i.size = i.kind == Kind::File ? uint64_t(b.nFileSizeHigh) << 32 | b.nFileSizeLow : 0;
    i.used = i.size;
    if (i.kind == Kind::File && a & (FILE_ATTRIBUTE_COMPRESSED | FILE_ATTRIBUTE_SPARSE_FILE)) {
        DWORD high = 0;
        const DWORD low = GetCompressedFileSizeW(w.c_str(), &high);
        if (low != INVALID_FILE_SIZE || GetLastError() == NO_ERROR) i.used = std::min(i.size, uint64_t(high) << 32 | low);
    }
    i.mtime = ((int64_t(b.ftLastWriteTime.dwHighDateTime) << 32 | b.ftLastWriteTime.dwLowDateTime) - Epoch) * 100;
    i.device = i.mount = b.dwVolumeSerialNumber;
    i.inode = uint64_t(b.nFileIndexHigh) << 32 | b.nFileIndexLow;
    i.mode = a;
    i.compressed = a & FILE_ATTRIBUTE_COMPRESSED;
    return i;
}

std::vector<fs::path> names(const fs::path &dir, Error &e) {
    std::vector<fs::path> list;
    e.clear();
    WIN32_FIND_DATAW d;
    const HANDLE f = FindFirstFileExW((whole(dir) + L"\\*").c_str(), FindExInfoBasic, &d, FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH);
    if (f == INVALID_HANDLE_VALUE) { if (GetLastError() != ERROR_FILE_NOT_FOUND) e = last(); return list; }
    do {
        if (wcscmp(d.cFileName, L".") != 0 && wcscmp(d.cFileName, L"..") != 0) list.emplace_back(d.cFileName);
    } while (FindNextFileW(f, &d));
    if (GetLastError() != ERROR_NO_MORE_FILES) e = last();
    FindClose(f);
    return list;
}

Error makeDir(const fs::path &p, uint32_t) { return CreateDirectoryW(whole(p).c_str(), nullptr) ? Error() : last(); }

// read only is only a mark here, and it must not keep a file from leaving when that was asked for
template <typename F> static Error unmarked(const std::wstring &w, F f) {
    if (f()) return {};
    const DWORD e = GetLastError(), a = GetFileAttributesW(w.c_str());
    if (e != ERROR_ACCESS_DENIED || a == INVALID_FILE_ATTRIBUTES || !(a & FILE_ATTRIBUTE_READONLY)) return code(e);
    SetFileAttributesW(w.c_str(), a & ~DWORD(FILE_ATTRIBUTE_READONLY));
    if (f()) return {};
    const DWORD again = GetLastError();
    SetFileAttributesW(w.c_str(), a);
    return code(again);
}
Error removeFile(const fs::path &p) {
    const std::wstring w = whole(p);
    const DWORD a = GetFileAttributesW(w.c_str());
    // a link to a folder goes as a folder does; what it points to stays
    if (a != INVALID_FILE_ATTRIBUTES && a & FILE_ATTRIBUTE_DIRECTORY && a & FILE_ATTRIBUTE_REPARSE_POINT) return RemoveDirectoryW(w.c_str()) ? Error() : last();
    return unmarked(w, [&] { return DeleteFileW(w.c_str()); });
}
Error removeDir(const fs::path &p) { const std::wstring w = whole(p); return unmarked(w, [&] { return RemoveDirectoryW(w.c_str()); }); }
bool unlock(const fs::path &, bool, uint32_t) { return false; }

Error rename(const fs::path &from, const fs::path &to, bool replace) {
    const std::wstring a = whole(from), b = whole(to);
    // an antivirus or the indexer holds a new file for an instant
    for (int tries = 0;; ++tries) {
        if (MoveFileExW(a.c_str(), b.c_str(), replace ? MOVEFILE_REPLACE_EXISTING : 0)) return {};
        const DWORD e = GetLastError();
        if ((e != ERROR_SHARING_VIOLATION && e != ERROR_ACCESS_DENIED) || tries == 5) return code(e);
        Sleep(DWORD(20 << tries));
    }
}

Error copyLink(const fs::path &from, const fs::path &to) {
    Error e;
    const fs::path target = fs::read_symlink(from, e);
    if (e) return e;
    if (GetFileAttributesW(whole(from).c_str()) & FILE_ATTRIBUTE_DIRECTORY) fs::create_directory_symlink(target, to, e); else fs::create_symlink(target, to, e);
    return e;
}

namespace { struct Going { Control &c; const std::function<void(uint64_t)> &sent; uint64_t at = 0; }; }
static DWORD CALLBACK step(LARGE_INTEGER, LARGE_INTEGER moved, LARGE_INTEGER, LARGE_INTEGER, DWORD, DWORD, HANDLE, HANDLE, LPVOID data) {
    auto *g = static_cast<Going *>(data);
    const uint64_t n = uint64_t(moved.QuadPart);
    if (n > g->at) { g->sent(n - g->at); g->at = n; }
    return g->c.go() ? PROGRESS_CONTINUE : PROGRESS_CANCEL;
}

Error copyFile(const fs::path &from, const fs::path &part, uint64_t hold, bool flush, Control &c, const std::function<void(uint64_t)> &sent, bool &changed) {
    changed = false;
    if (!c.go()) return std::make_error_code(std::errc::operation_canceled);
    Error e;
    const Info before = look(from, e);
    if (e) return e;
    if (before.kind != Kind::File) return code(ERROR_FILE_NOT_FOUND);
    const std::wstring a = whole(from), b = whole(part);
    Going g{c, sent};
    // the system's own copy: dates, marks and streams come along, disks that can share the blocks do, and a share copies by itself.
    // Big ones go past the memory, or it fills up and the progress lies.
    const DWORD flags = COPY_FILE_FAIL_IF_EXISTS | COPY_FILE_ALLOW_DECRYPTED_DESTINATION | (before.size > (hold ? 1u << 20 : 256u << 20) ? COPY_FILE_NO_BUFFERING : 0);
    if (!CopyFileExW(a.c_str(), b.c_str(), step, &g, nullptr, flags)) {
        const DWORD why = GetLastError();
        if (why != ERROR_FILE_EXISTS && why != ERROR_ALREADY_EXISTS) removeFile(part);
        return c.cancelled() || why == ERROR_REQUEST_ABORTED ? std::make_error_code(std::errc::operation_canceled) : code(why);
    }
    const Info now = look(from, e);
    changed = e || now.size != before.size || now.mtime != before.mtime;
    if (flush) {
        const DWORD marks = GetFileAttributesW(b.c_str());
        if (marks & FILE_ATTRIBUTE_READONLY) SetFileAttributesW(b.c_str(), marks & ~DWORD(FILE_ATTRIBUTE_READONLY));
        DWORD bad = 0;
        {
            const Handle h(CreateFileW(b.c_str(), GENERIC_WRITE, ShareAll, nullptr, OPEN_EXISTING, 0, nullptr));
            if (!h || !FlushFileBuffers(h.h)) bad = GetLastError();
        }
        if (marks & FILE_ATTRIBUTE_READONLY) SetFileAttributesW(b.c_str(), marks);
        if (bad) { removeFile(part); return code(bad); }
    }
    return {};
}

void likeDir(const fs::path &from, const Info &was, const fs::path &to) {
    const DWORD a = GetFileAttributesW(whole(from).c_str());
    const std::wstring w = whole(to);
    {
        const Handle h(CreateFileW(w.c_str(), FILE_WRITE_ATTRIBUTES, ShareAll, nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr));
        const int64_t t = was.mtime / 100 + Epoch;
        const FILETIME f{DWORD(t & 0xFFFFFFFF), DWORD(t >> 32)};
        if (h) SetFileTime(h.h, nullptr, nullptr, &f);
    }
    constexpr DWORD Keep = FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM | FILE_ATTRIBUTE_READONLY;
    if (a != INVALID_FILE_ATTRIBUTES && a & Keep) SetFileAttributesW(w.c_str(), GetFileAttributesW(w.c_str()) | (a & Keep));
}

bool sameContent(const fs::path &a, const fs::path &b, Control &c) {
    const auto open = [](const fs::path &p) { return CreateFileW(whole(p).c_str(), GENERIC_READ, ShareAll, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr); };
    const Handle x(open(a)), y(open(b));
    if (!x || !y) return false;
    std::vector<char> p(1 << 20), q(1 << 20);
    for (;;) {
        DWORD n = 0, m = 0;
        if (!c.go() || !ReadFile(x.h, p.data(), DWORD(p.size()), &n, nullptr) || !ReadFile(y.h, q.data(), DWORD(q.size()), &m, nullptr)) return false;
        if (n != m || memcmp(p.data(), q.data(), n) != 0) return false;
        if (n == 0) return true;
    }
}

static std::wstring volume(const fs::path &p) {
    wchar_t root[MAX_PATH + 1] = {};
    return GetVolumePathNameW(p.c_str(), root, MAX_PATH) ? root : p.root_path().native();
}

Lanes lanes(const fs::path &p) {
    const int cores = std::max(2, int(std::thread::hardware_concurrency()));
    const std::wstring root = volume(p);
    const UINT type = GetDriveTypeW(root.c_str());
    if (type == DRIVE_REMOTE || root.starts_with(L"\\\\")) return {4, 16, true, false, false};
    if (type == DRIVE_RAMDISK) return {4, cores, false, false, false};
    if (type != DRIVE_FIXED || root.size() < 2 || root[1] != L':') return {1, 1, false, true, true};
    const Handle h(CreateFileW((L"\\\\.\\" + root.substr(0, 2)).c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr));
    if (!h) return {};
    DWORD got = 0;
    STORAGE_PROPERTY_QUERY q{};
    q.QueryType = PropertyStandardQuery;
    q.PropertyId = StorageDeviceSeekPenaltyProperty;
    DEVICE_SEEK_PENALTY_DESCRIPTOR seek{};
    if (DeviceIoControl(h.h, IOCTL_STORAGE_QUERY_PROPERTY, &q, sizeof q, &seek, sizeof seek, &got, nullptr) && seek.IncursSeekPenalty) return {1, 1, false, false, true};
    q.PropertyId = StorageAdapterProperty;
    STORAGE_ADAPTER_DESCRIPTOR bus{};
    if (DeviceIoControl(h.h, IOCTL_STORAGE_QUERY_PROPERTY, &q, sizeof q, &bus, sizeof bus, &got, nullptr)) {
        if (bus.BusType == BusTypeUsb) return {1, 1, false, true, true};
        if (bus.BusType == BusTypeNvme) return {std::min(8, cores), cores, false, false, false};
    }
    return {};
}

bool shares(const fs::path &, const fs::path &) { return false; }
bool ntfs(const fs::path &p) {
    wchar_t name[32] = {};
    return GetVolumeInformationW(volume(p).c_str(), nullptr, 0, nullptr, nullptr, nullptr, name, 32) && wcscmp(name, L"NTFS") == 0;
}
uint64_t freeSpace(const fs::path &dir, Error &e) {
    ULARGE_INTEGER n{};
    e.clear();
    if (!GetDiskFreeSpaceExW(whole(dir).c_str(), &n, nullptr, nullptr)) e = last();
    return n.QuadPart;
}
Error writable(const fs::path &dir) {
    const Handle h(CreateFileW(whole(dir).c_str(), FILE_ADD_FILE, ShareAll, nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr));
    return h ? Error() : last();
}
Error flushAll(const fs::path &) { return {}; }          // a whole volume only for an administrator: here each file was flushed on its own

std::string explain(const Error &e) {
    if (e.category() == std::system_category()) switch (DWORD(e.value())) {
    case ERROR_DISK_FULL: case ERROR_HANDLE_DISK_FULL: return "The disk is full";
    case ERROR_ACCESS_DENIED: return "Not allowed: it needs an administrator, or a program is using it";
    case ERROR_SHARING_VIOLATION: case ERROR_LOCK_VIOLATION: return "A program is using it";
    case ERROR_WRITE_PROTECT: return "The disk only allows reading";
    case ERROR_FILE_TOO_LARGE: return "The file is too big for this kind of disk (FAT32 goes up to 4 GB)";
    case ERROR_INVALID_NAME: return "This disk does not accept the name";
    case ERROR_FILENAME_EXCED_RANGE: return "The name is too long for this disk";
    case ERROR_CRC: case ERROR_IO_DEVICE: return "The disk failed to read or write";
    case ERROR_FILE_NOT_FOUND: case ERROR_PATH_NOT_FOUND: return "It is not there anymore";
    case ERROR_FILE_EXISTS: case ERROR_ALREADY_EXISTS: return "Something with this name is already there";
    case ERROR_NOT_READY: case ERROR_DEV_NOT_EXIST: case ERROR_DEVICE_NOT_CONNECTED: return "The disk was removed";
    case ERROR_NETNAME_DELETED: case ERROR_BAD_NETPATH: case ERROR_BAD_NET_NAME: case ERROR_UNEXP_NET_ERR: case ERROR_SEM_TIMEOUT: return "The share stopped answering";
    case ERROR_NOT_SAME_DEVICE: return "It is on another disk";
    case ERROR_PRIVILEGE_NOT_HELD: return "Windows only lets an administrator make a link";
    default: break;
    }
    return e.message();
}

std::string utf8(const fs::path &p) { const std::u8string s = p.u8string(); return {s.begin(), s.end()}; }
fs::path fromUtf8(const std::string &s) { return std::u8string(s.begin(), s.end()); }

Held::~Held() { drop(false); }
bool Held::take(const fs::path &p, bool create) {
    drop(false);
    m_handle = CreateFileW(whole(p).c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, create ? CREATE_NEW : OPEN_EXISTING, 0, nullptr);          // shared with nobody
    if (m_handle == INVALID_HANDLE_VALUE) { m_handle = nullptr; return false; }
    m_path = p;
    return true;
}
bool Held::write(const std::string &t) {
    DWORD n = 0;
    SetFilePointer(m_handle, 0, nullptr, FILE_BEGIN);
    return m_handle && WriteFile(m_handle, t.data(), DWORD(t.size()), &n, nullptr) && n == t.size() && SetEndOfFile(m_handle) && FlushFileBuffers(m_handle);
}
std::string Held::read() {
    std::string s;
    std::vector<char> b(65536);
    SetFilePointer(m_handle, 0, nullptr, FILE_BEGIN);
    for (DWORD n = 0; m_handle && ReadFile(m_handle, b.data(), DWORD(b.size()), &n, nullptr) && n;) s.append(b.data(), n);
    return s;
}
void Held::drop(bool remove) {
    if (!m_handle) return;
    CloseHandle(m_handle);
    m_handle = nullptr;
    if (remove) DeleteFileW(whole(m_path).c_str());
}

}  // namespace engine::disk
#endif
