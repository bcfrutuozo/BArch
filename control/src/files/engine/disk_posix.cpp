#ifndef _WIN32
#include "disk.h"

#include <algorithm>
#include <cerrno>
#include <climits>
#include <cstring>
#include <fstream>
#include <memory>
#include <sstream>
#include <thread>

#include <dirent.h>
#include <fcntl.h>
#include <linux/btrfs.h>
#include <linux/fs.h>
#include <linux/magic.h>
#include <sys/file.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/statfs.h>
#include <sys/statvfs.h>
#include <sys/sysmacros.h>
#include <sys/xattr.h>
#include <unistd.h>

namespace engine::disk {

static Error last() { return {errno, std::generic_category()}; }

namespace {
struct Fd {
    int fd;
    explicit Fd(int f) : fd(f) {}
    ~Fd() { if (fd >= 0) ::close(fd); }
    Fd(const Fd &) = delete;
    Fd &operator=(const Fd &) = delete;
    Error close() { const int f = fd; fd = -1; return ::close(f) == 0 || errno == EINTR ? Error() : last(); }          // a share tells of a failed write here
};
}  // namespace

static Info read(const struct statx &s) {
    Info i;
    i.kind = S_ISREG(s.stx_mode) ? Kind::File : S_ISDIR(s.stx_mode) ? Kind::Dir : S_ISLNK(s.stx_mode) ? Kind::Link : Kind::Other;
    i.size = s.stx_size;
    i.used = std::min<uint64_t>(s.stx_blocks * 512, s.stx_size);
    i.mtime = int64_t(s.stx_mtime.tv_sec) * 1000000000 + s.stx_mtime.tv_nsec;
    i.device = makedev(s.stx_dev_major, s.stx_dev_minor);
    i.inode = s.stx_ino;
    i.mount = s.stx_mnt_id;
    i.mode = s.stx_mode & 07777;
    i.compressed = s.stx_attributes & STATX_ATTR_COMPRESSED;
    return i;
}

Info look(const fs::path &p, Error &e) {
    struct statx s{};
    e.clear();
    if (statx(AT_FDCWD, p.c_str(), AT_SYMLINK_NOFOLLOW | AT_NO_AUTOMOUNT, STATX_BASIC_STATS | STATX_MNT_ID, &s) != 0) {
        if (errno != ENOENT && errno != ENOTDIR) e = last();
        return {};
    }
    return read(s);
}

std::vector<fs::path> names(const fs::path &dir, Error &e) {
    std::vector<fs::path> list;
    e.clear();
    std::unique_ptr<DIR, int (*)(DIR *)> d(opendir(dir.c_str()), closedir);
    if (!d) { e = last(); return list; }
    for (errno = 0; const dirent *n = readdir(d.get()); errno = 0)
        if (strcmp(n->d_name, ".") != 0 && strcmp(n->d_name, "..") != 0) list.emplace_back(n->d_name);
    if (errno) e = last();          // cut short: the rest of the folder must not be taken as not there
    return list;
}

Error makeDir(const fs::path &p, uint32_t mode) { return ::mkdir(p.c_str(), mode_t((mode | 0700) & 0777)) == 0 ? Error() : last(); }
Error removeFile(const fs::path &p) { return ::unlink(p.c_str()) == 0 ? Error() : last(); }
Error removeDir(const fs::path &p) { return ::rmdir(p.c_str()) == 0 ? Error() : last(); }

bool unlock(const fs::path &dir, bool on, uint32_t mode) {
    struct stat s;
    if (lstat(dir.c_str(), &s) != 0 || !S_ISDIR(s.st_mode) || s.st_uid != geteuid()) return false;
    if (!on) return ::chmod(dir.c_str(), mode_t(mode)) == 0;
    return (s.st_mode & 0700) != 0700 && ::chmod(dir.c_str(), (s.st_mode & 07777) | 0700) == 0;
}

Error rename(const fs::path &from, const fs::path &to, bool replace) {
    if (replace) return ::rename(from.c_str(), to.c_str()) == 0 ? Error() : last();
    if (renameat2(AT_FDCWD, from.c_str(), AT_FDCWD, to.c_str(), RENAME_NOREPLACE) == 0) return {};
    if (errno != EINVAL && errno != ENOSYS && errno != EOPNOTSUPP) return last();
    const int why = errno;
    struct stat s;
    if (lstat(to.c_str(), &s) == 0) return {EEXIST, std::generic_category()};
    if (errno != ENOENT) return last();
    if (::rename(from.c_str(), to.c_str()) == 0) return {};
    return errno == EINVAL ? Error(why, std::generic_category()) : last();
}

Error copyLink(const fs::path &from, const fs::path &to) {
    std::string target(PATH_MAX, 0);
    const ssize_t n = readlink(from.c_str(), target.data(), target.size());
    if (n < 0) return last();
    target.resize(size_t(n));
    if (symlink(target.c_str(), to.c_str()) != 0) return last();
    struct stat s;
    if (lstat(from.c_str(), &s) == 0) {
        const timespec t[2] = {s.st_atim, s.st_mtim};
        utimensat(AT_FDCWD, to.c_str(), t, AT_SYMLINK_NOFOLLOW);
    }
    return {};
}

// tags, comments, access lists; what belongs to the system (security., trusted.) stays behind, and a disk without them is no failure
static void copyAttributes(int in, int out) {
    ssize_t n = flistxattr(in, nullptr, 0);
    if (n <= 0) return;
    std::string all(size_t(n), 0), value;
    n = flistxattr(in, all.data(), all.size());
    for (ssize_t at = 0; at < n; at += ssize_t(strlen(all.data() + at)) + 1) {
        const char *name = all.data() + at;
        if (strncmp(name, "user.", 5) != 0 && strncmp(name, "system.posix_acl_", 17) != 0) continue;
        ssize_t size = fgetxattr(in, name, nullptr, 0);
        if (size < 0) continue;
        value.resize(size_t(size));
        size = fgetxattr(in, name, value.data(), value.size());
        if (size >= 0) fsetxattr(out, name, value.data(), size_t(size), 0);
    }
}

static void like(int in, int out, const struct stat &s) {
    copyAttributes(in, out);
    // "run as its owner" means another thing once the owner is me
    const mode_t mode = s.st_mode & (s.st_uid == geteuid() ? 07777 : 0777);
    struct stat o;
    if (fstat(out, &o) != 0 || (o.st_mode & 07777) != mode) { if (fchmod(out, mode) != 0) { /* FAT and shares keep one of their own */ } }          // a trip to the NAS each
    const timespec t[2] = {s.st_atim, s.st_mtim};
    futimens(out, t);
}

Error copyFile(const fs::path &from, const fs::path &part, uint64_t hold, bool flush, Control &c, const std::function<void(uint64_t)> &sent, bool &changed) {
    changed = false;
    if (!c.go()) return std::make_error_code(std::errc::operation_canceled);
    Fd in(open(from.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK));          // non blocking: one that became a pipe must not hold it
    if (in.fd < 0) return last();
    struct stat s;
    if (fstat(in.fd, &s) != 0) return last();
    if (!S_ISREG(s.st_mode)) return std::make_error_code(std::errc::invalid_argument);
    Fd out(open(part.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC | O_NOFOLLOW, 0600));
    if (out.fd < 0) return last();
    const auto fail = [&](Error e) { out.close(); ::unlink(part.c_str()); return e; };

    const off_t size = s.st_size;
    struct statfs kind;
    if (size > 0xFFFFFFFFLL && fstatfs(out.fd, &kind) == 0 && kind.f_type == MSDOS_SUPER_MAGIC) return fail({EFBIG, std::generic_category()});          // now, not after 4 GB
    if (size > 0 && ioctl(out.fd, FICLONE, in.fd) == 0) {
        sent(uint64_t(size));
    } else {
        posix_fadvise(in.fd, 0, 0, POSIX_FADV_SEQUENTIAL);
        constexpr size_t Buffer = 1 << 20;
        const off_t most = off_t(hold);
        std::unique_ptr<char[]> buffer;
        bool kernel = true;
        const bool holes = size > 0 && off_t(s.st_blocks) * 512 < size;
        off_t at = 0, held = 0;
        for (;;) {
            if (!c.go()) return fail(std::make_error_code(std::errc::operation_canceled));
            off_t stop = LLONG_MAX;
            if (holes) {
                const off_t data = lseek(in.fd, at, SEEK_DATA);
                if (data < 0 && errno == ENXIO) {          // nothing but emptiness until the end
                    if (at < size) sent(uint64_t(size - at));
                    at = std::max(at, size);
                    break;
                }
                if (data > at) { sent(uint64_t(data - at)); at = data; }
                const off_t end = lseek(in.fd, at, SEEK_HOLE);
                if (end > at) stop = end;
            }
            ssize_t n = -1;
            if (kernel) {
                off_t a = at, b = at;
                n = copy_file_range(in.fd, &a, out.fd, &b, size_t(std::min<off_t>(stop - at, most ? std::min<off_t>(most, 16 << 20) : 16 << 20)), 0);
                if (n < 0 && errno == EINTR) continue;
                // some file systems refuse it, others answer "nothing left" at once: the plain way decides
                if (n < 0 && (errno == ENOSPC || errno == EDQUOT || errno == EFBIG || errno == EIO)) return fail(last());
                if (n <= 0) { kernel = false; continue; }
            } else {
                if (!buffer) buffer = std::make_unique<char[]>(Buffer);
                n = pread(in.fd, buffer.get(), size_t(std::min<off_t>(stop - at, Buffer)), at);
                if (n < 0 && errno == EINTR) continue;
                if (n < 0) return fail(last());
                if (n == 0) break;
                for (ssize_t done = 0; done < n;) {
                    const ssize_t w = pwrite(out.fd, buffer.get() + done, size_t(n - done), at + done);
                    if (w < 0 && errno == EINTR) continue;
                    if (w <= 0) return fail(w < 0 ? last() : std::make_error_code(std::errc::io_error));
                    done += w;
                }
            }
            at += n;
            sent(uint64_t(n));
            if (most && at - held >= most) {
                // the piece before must be on the disk: without this the memory takes it all at once and the end lasts minutes
                sync_file_range(out.fd, held, at - held, SYNC_FILE_RANGE_WRITE);
                if (held > 0) sync_file_range(out.fd, std::max<off_t>(0, held - most - (16 << 20)), std::min<off_t>(held, most + (16 << 20)), SYNC_FILE_RANGE_WAIT_BEFORE | SYNC_FILE_RANGE_WRITE | SYNC_FILE_RANGE_WAIT_AFTER);
                held = at;
            }
        }
        if (holes && ftruncate(out.fd, at) != 0) return fail(last());
        struct stat o;
        if (fstat(out.fd, &o) != 0) return fail(last());
        if (o.st_size != at) return fail(std::make_error_code(std::errc::io_error));
    }
    struct stat now;
    if (fstat(in.fd, &now) != 0) return fail(last());
    changed = now.st_size != s.st_size || now.st_mtim.tv_sec != s.st_mtim.tv_sec || now.st_mtim.tv_nsec != s.st_mtim.tv_nsec;
    like(in.fd, out.fd, s);
    if (flush && fdatasync(out.fd) != 0) return fail(last());
    if (const Error e = out.close()) { ::unlink(part.c_str()); return e; }
    return {};
}

void likeDir(const fs::path &from, const Info &was, const fs::path &to) {
    Fd out(open(to.c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC));
    if (out.fd < 0) return;
    struct stat s;
    Fd in(open(from.c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC));
    if (in.fd >= 0 && fstat(in.fd, &s) == 0) copyAttributes(in.fd, out.fd);
    if (fchmod(out.fd, mode_t(was.mode & 01777)) != 0) { /* as above */ }
    // as planned, not as it is now: taking files out of the source changed its date
    timespec t[2];
    t[0].tv_sec = 0;
    t[0].tv_nsec = UTIME_OMIT;
    t[1].tv_sec = was.mtime / 1000000000;
    t[1].tv_nsec = was.mtime % 1000000000;
    if (t[1].tv_nsec < 0) { t[1].tv_nsec += 1000000000; --t[1].tv_sec; }
    futimens(out.fd, t);
}

bool sameContent(const fs::path &a, const fs::path &b, Control &c) {
    Fd x(open(a.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW)), y(open(b.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW));
    if (x.fd < 0 || y.fd < 0) return false;
    std::vector<char> p(1 << 20), q(1 << 20);
    const auto fill = [](int fd, std::vector<char> &v) {
        size_t n = 0;
        while (n < v.size()) {
            const ssize_t r = ::read(fd, v.data() + n, v.size() - n);
            if (r < 0 && errno == EINTR) continue;
            if (r < 0) return ssize_t(-1);
            if (r == 0) break;
            n += size_t(r);
        }
        return ssize_t(n);
    };
    for (;;) {
        if (!c.go()) return false;
        const ssize_t n = fill(x.fd, p), m = fill(y.fd, q);
        if (n < 0 || n != m || memcmp(p.data(), q.data(), size_t(n)) != 0) return false;
        if (n == 0) return true;
    }
}

// ---- which disk it is
static std::string firstLine(const fs::path &p) { std::ifstream f(p); std::string s; std::getline(f, s); return s; }

static void judge(const fs::path &block, Lanes &worst, int depth = 0) {
    Error e;
    fs::path real = fs::canonical(block, e);
    if (e || depth > 4) return;
    bool below = false;
    for (fs::directory_iterator it(real / "slaves", e), end; !e && it != end; it.increment(e)) { below = true; judge(it->path(), worst, depth + 1); }
    if (below) return;          // encrypted, a volume: the disk under it is what counts
    if (fs::exists(real / "partition", e)) real = real.parent_path();
    const std::string name = real.filename();
    const int cores = std::max(2, int(std::thread::hardware_concurrency()));
    Lanes l{4, 8, false, false, true};
    if (real.string().find("/usb") != std::string::npos) l = {1, 1, false, true, true};
    else if (firstLine(real / "queue/rotational") == "1") l = {1, 1, false, false, true};
    else if (name.starts_with("nvme")) l = {std::min(8, cores), cores, false, false, false};
    if (l.max < worst.max) worst = l;
}

Lanes lanes(const fs::path &p) {
    const int cores = std::max(2, int(std::thread::hardware_concurrency()));
    fs::path at = p;
    struct statfs f{};
    while (statfs(at.c_str(), &f) != 0) { if (!at.has_relative_path()) return {}; at = at.parent_path(); }
    switch (static_cast<unsigned long>(f.f_type)) {
    case 0xFF534D42UL: case 0xFE534D42UL: case NFS_SUPER_MAGIC: case FUSE_SUPER_MAGIC: return {4, 16, true, false, true};
    case TMPFS_MAGIC: case RAMFS_MAGIC: return {4, cores, false, false, false};
    default: break;
    }
    struct statx s{};
    if (statx(AT_FDCWD, at.c_str(), AT_NO_AUTOMOUNT, STATX_MNT_ID, &s) != 0) return {};
    // btrfs gives numbers of its own: the mount says which device it is
    std::ifstream mounts("/proc/self/mountinfo");
    for (std::string line; std::getline(mounts, line);) {
        std::istringstream in(line);
        uint64_t id = 0;
        in >> id;
        if (id != s.stx_mnt_id) continue;
        const size_t dash = line.find(" - ");
        if (dash == std::string::npos) break;
        std::istringstream rest(line.substr(dash + 3));
        std::string type, source;
        rest >> type >> source;
        struct stat d;
        if (stat(source.c_str(), &d) != 0 || !S_ISBLK(d.st_mode)) break;
        Lanes l{4, INT_MAX, false, false, true};
        judge("/sys/dev/block/" + std::to_string(major(d.st_rdev)) + ":" + std::to_string(minor(d.st_rdev)), l);
        return l.max == INT_MAX ? Lanes{} : l;
    }
    return {};
}

static bool fileSystem(const fs::path &p, unsigned long &type, std::string &id) {
    Fd f(open(p.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC));
    if (f.fd < 0) f.fd = open(p.parent_path().c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    struct statfs s;
    if (f.fd < 0 || fstatfs(f.fd, &s) != 0) return false;
    type = static_cast<unsigned long>(s.f_type);
    btrfs_ioctl_fs_info_args a{};
    if (type == BTRFS_SUPER_MAGIC && ioctl(f.fd, BTRFS_IOC_FS_INFO, &a) == 0) id.assign(reinterpret_cast<const char *>(a.fsid), sizeof a.fsid);
    return true;
}

bool shares(const fs::path &a, const fs::path &b) {
    unsigned long x = 0, y = 0;
    std::string p, q;
    return fileSystem(a, x, p) && fileSystem(b, y, q) && x == y && !p.empty() && p == q;
}

bool ntfs(const fs::path &p) {
    unsigned long type = 0;
    std::string id;
    return fileSystem(p, type, id) && (type == 0x7366746EUL || type == 0x5346544EUL);
}

uint64_t freeSpace(const fs::path &dir, Error &e) {
    struct statvfs s;
    e.clear();
    if (statvfs(dir.c_str(), &s) != 0) { e = last(); return 0; }
    return uint64_t(s.f_bavail) * s.f_frsize;
}

Error writable(const fs::path &dir) { return faccessat(AT_FDCWD, dir.c_str(), W_OK | X_OK, AT_EACCESS) == 0 ? Error() : last(); }

Error flushAll(const fs::path &dir) {
    Fd f(open(dir.c_str(), O_RDONLY | O_CLOEXEC));
    if (f.fd < 0) return last();
    return syncfs(f.fd) == 0 ? Error() : last();
}

std::string explain(const Error &e) {
    if (e.category() == std::generic_category() || e.category() == std::system_category()) switch (e.value()) {
    case ENOSPC: return "The disk is full";
    case EDQUOT: return "Your space on this disk is used up";
    case EACCES: case EPERM: return "Not allowed: it belongs to someone else, or the disk does not support it";
    case EROFS: return "The disk only allows reading";
    case EFBIG: return "The file is too big for this kind of disk (FAT32 goes up to 4 GB)";
    case EINVAL: return "This disk does not accept the name or the kind of file";
    case ENAMETOOLONG: return "The name is too long for this disk";
    case EIO: return "The disk failed to read or write";
    case ENOENT: return "It is not there anymore";
    case EEXIST: return "Something with this name is already there";
    case ENOTEMPTY: return "The folder is not empty";
    case EBUSY: case ETXTBSY: return "A program is using it";
    case ENODEV: case ENXIO: case ESTALE: return "The disk was removed";
    case EHOSTDOWN: case EHOSTUNREACH: case ENOTCONN: case ETIMEDOUT: case ECONNABORTED: case ECONNRESET: return "The share stopped answering";
    case EXDEV: return "It is on another disk";
    default: break;
    }
    return e.message();
}

std::string utf8(const fs::path &p) { return p.string(); }
fs::path fromUtf8(const std::string &s) { return s; }

Held::~Held() { drop(false); }
bool Held::take(const fs::path &p, bool create) {
    drop(false);
    m_fd = open(p.c_str(), O_RDWR | O_CLOEXEC | (create ? O_CREAT | O_EXCL : 0), 0600);
    if (m_fd < 0) return false;
    if (flock(m_fd, LOCK_EX | LOCK_NB) != 0) { drop(false); return false; }
    m_path = p;
    return true;
}
bool Held::write(const std::string &t) {
    return m_fd >= 0 && ftruncate(m_fd, 0) == 0 && pwrite(m_fd, t.data(), t.size(), 0) == ssize_t(t.size()) && fdatasync(m_fd) == 0;
}
std::string Held::read() {
    std::string s;
    char b[65536];
    for (ssize_t n; m_fd >= 0 && (n = pread(m_fd, b, sizeof b, off_t(s.size()))) > 0;) s.append(b, size_t(n));
    return s;
}
void Held::drop(bool remove) {
    if (m_fd < 0) return;
    if (remove) ::unlink(m_path.c_str());
    ::close(m_fd);
    m_fd = -1;
}

}  // namespace engine::disk
#endif
