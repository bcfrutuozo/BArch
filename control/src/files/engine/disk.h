// What the copy engine asks of the system, one step at a time: disk_posix.cpp on Linux, disk_win.cpp on Windows. No Qt here, so
// the engine can be tried without a window and its Windows side compiled on Linux.
#pragma once
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <mutex>
#include <string>
#include <system_error>
#include <vector>

namespace engine {

namespace fs = std::filesystem;
using Error = std::error_code;

enum class Kind : uint8_t { None, File, Dir, Link, Other };

struct Info {
    Kind kind = Kind::None;
    uint64_t size = 0, used = 0;          // used: on the disk, less than size when it has holes or is compressed
    int64_t mtime = 0;                    // ns since 1970
    uint64_t device = 0, inode = 0, mount = 0;
    uint32_t mode = 0;
    bool compressed = false;              // by the file system, on request (NTFS)
};

// what stops a copy half way: read before every piece
class Control {
public:
    void cancel() { { std::lock_guard g(m_lock); m_cancel = true; } m_wake.notify_all(); }
    void pause(bool on) { { std::lock_guard g(m_lock); m_pause = on; } m_wake.notify_all(); }
    bool cancelled() const { return m_cancel; }
    bool paused() const { return m_pause; }
    bool go() {          // waits while paused; false: cancelled
        if (m_pause && !m_cancel) { std::unique_lock l(m_lock); m_wake.wait(l, [this] { return !m_pause || m_cancel; }); }
        return !m_cancel;
    }
private:
    std::atomic<bool> m_cancel{false}, m_pause{false};
    std::mutex m_lock;
    std::condition_variable m_wake;
};

// how many files at a time a disk is worth: it starts with `start` and is never given more than `max`
struct Lanes {
    int start = 4, max = 8;
    bool network = false, removable = false, slow = false;
    uint64_t hold() const { return !slow ? 0 : max == 1 ? 4 << 20 : 32 << 20; }          // how much may wait in memory, so that the progress is true
};

namespace disk {
Info look(const fs::path &p, Error &e);                         // never follows a link; nothing there: Kind::None and no error
std::vector<fs::path> names(const fs::path &dir, Error &e);
Error makeDir(const fs::path &p, uint32_t mode = 0777);         // already there: an error
Error removeFile(const fs::path &p);                            // a file or a link, never a folder
Error removeDir(const fs::path &p);                             // only if empty
bool unlock(const fs::path &dir, bool on, uint32_t mode = 0);          // lets things be taken out of a folder of mine that is read only; off: as it was
Error rename(const fs::path &from, const fs::path &to, bool replace);
Error copyLink(const fs::path &from, const fs::path &to);
// into `part`, a file that must not exist yet, with dates, permissions and attributes; `sent` gets the bytes as they go.
// `changed`: the source was written to meanwhile. `flush`: on the disk before it returns.
Error copyFile(const fs::path &from, const fs::path &part, uint64_t hold, bool flush, Control &c, const std::function<void(uint64_t)> &sent, bool &changed);
void likeDir(const fs::path &from, const Info &was, const fs::path &to);          // permissions and dates of a folder, once it is full
bool sameContent(const fs::path &a, const fs::path &b, Control &c);
Lanes lanes(const fs::path &p);
bool shares(const fs::path &a, const fs::path &b);              // a copy between them takes no room (reflink)
bool ntfs(const fs::path &p);
uint64_t freeSpace(const fs::path &dir, Error &e);
Error writable(const fs::path &dir);                            // may something be created or removed in it
Error flushAll(const fs::path &dir);                            // everything written to its disk is there when it returns
std::string explain(const Error &e);
std::string utf8(const fs::path &p);
fs::path fromUtf8(const std::string &s);
// a file only this process holds: to know, later, whether who wrote it is still there
class Held {
public:
    Held() = default;
    ~Held();
    Held(const Held &) = delete;
    Held &operator=(const Held &) = delete;
    bool take(const fs::path &p, bool create);
    bool write(const std::string &text);
    std::string read();
    void drop(bool remove);
private:
    fs::path m_path;
#ifdef _WIN32
    void *m_handle = nullptr;
#else
    int m_fd = -1;
#endif
};
}  // namespace disk

}  // namespace engine
