#include "operation.h"

#include <algorithm>
#include <chrono>
#include <random>
#include <thread>

namespace engine {

using Clock = std::chrono::steady_clock;
static constexpr int64_t Second = 1000000000;
static constexpr const char *Prefix = ".~barch-";
static constexpr uint64_t PerFile = 128 << 10;          // what opening and closing a file is worth, in bytes, for the time left

static std::string newId() {
    std::random_device r;
    std::string s;
    for (int i = 0; i < 8; ++i) s += "0123456789abcdefghjkmnpqrstvwxyz"[r() % 32];
    return s;
}
// FAT keeps the date in steps of two seconds
static bool sameDate(int64_t a, int64_t b) { return (a > b ? a - b : b - a) <= 2 * Second; }
static bool same(const Info &a, const Info &b) { return a.kind == b.kind && a.size == b.size && sameDate(a.mtime, b.mtime); }
static bool sameFile(const Info &a, const Info &b) { return a.kind != Kind::None && a.inode && a.inode == b.inode && a.device == b.device; }

fs::path freeName(const fs::path &dir, const fs::path &name, bool folder, bool copy) {
    std::string stem = disk::utf8(name), ext;
    if (!folder) {
        size_t dot = stem.rfind('.');
        if (dot != std::string::npos && dot > 0 && stem.size() - dot <= 12 && stem.find(' ', dot) == std::string::npos) {
            const size_t before = dot >= 5 ? dot - 4 : std::string::npos;          // .tar.gz goes whole
            if (before != std::string::npos && stem.compare(before, 4, ".tar") == 0) dot = before;
            ext = stem.substr(dot);
            stem.resize(dot);
        }
    }
    unsigned n = copy ? 1 : 2;
    if (!copy && stem.ends_with(')')) {
        const size_t open = stem.rfind(" (");
        const std::string in = open == std::string::npos ? "" : stem.substr(open + 2, stem.size() - open - 3);
        if (open > 0 && !in.empty() && in.size() < 6 && std::all_of(in.begin(), in.end(), [](char c) { return c >= '0' && c <= '9'; })) {
            n = unsigned(std::stoul(in)) + 1;
            stem.resize(open);
        }
    }
    for (;; ++n) {
        const std::string mark = !copy ? " (" + std::to_string(n) + ")" : n == 1 ? " (copy)" : " (copy " + std::to_string(n) + ")";
        const fs::path tried = disk::fromUtf8(stem + mark + ext);
        Error e;
        if (disk::look(dir / tried, e).kind == Kind::None || e) return tried;          // an error is told by who writes there
    }
}

Operation::Operation(bool move, std::vector<Pair> pairs) : m_move(move), m_id(newId()), m_pairs(std::move(pairs)) {}
Operation::~Operation() = default;

fs::path Operation::fromOf(size_t i) const {
    const Item &it = m_items[i];
    return it.parent == Top ? it.from : fromOf(it.parent) / it.from;
}
fs::path Operation::toOf(size_t i) const {
    const Item &it = m_items[i];
    if (it.parent == Top || it.to.is_absolute()) return it.to;
    return m_items[it.parent].to / (it.to.empty() ? it.from : it.to);
}
void Operation::fail(const fs::path &p, const std::string &why) { std::lock_guard g(m_lock); fails.push_back({p, why}); }

// a full disk or one that went away stops everything: trying the other thousand files would only repeat it
static bool fatal(const Error &e) {
    using enum std::errc;
    for (const std::errc x : {no_space_on_device, read_only_file_system, no_such_device, no_such_device_or_address, host_unreachable, not_connected, timed_out,
                              connection_aborted, connection_reset})
        if (e == x) return true;
#ifndef _WIN32
    return e.value() == EDQUOT || e.value() == ESTALE || e.value() == EHOSTDOWN;
#else
    for (const int x : {112, 39, 19, 21, 55, 1167, 64, 53, 67, 59, 121}) if (e.value() == x) return true;          // disk full, write protected, not ready, unplugged, share gone
    return false;
#endif
}
void Operation::fail(size_t i, const Error &e) {
    m_items[i].state = State::Failed;
    if (e == std::errc::operation_canceled) return;
    fail(fromOf(i), disk::explain(e));
    if (!fatal(e)) return;
    std::lock_guard g(m_lock);
    if (stopped.empty()) stopped = disk::explain(e);
    m_halt = true;
}

void Operation::children(size_t at, const fs::path &from, const fs::path &to, bool exists, bool rename) {
    Error e;
    const std::vector<fs::path> list = disk::names(from, e);
    if (e) {
        fail(from, disk::explain(e));
        if (list.empty() && !exists) return;
    }
    for (const fs::path &n : list) {
        if (control.cancelled()) return;
        const fs::path f = from / n, t = to / n;
        const Info i = disk::look(f, e);
        if (e || i.kind == Kind::None) { if (e) fail(f, disk::explain(e)); continue; }
        if (m_move && !rename && i.mount != m_items[at].info.mount) { fail(f, "Another disk is mounted here: it was left as it is"); continue; }
        Info there;
        if (exists) there = disk::look(t, e);
        scan(at, f, t, i, there, rename);
    }
}

void Operation::scan(size_t parent, const fs::path &from, const fs::path &to, const Info &info, const Info &there, bool rename) {
    if (info.kind == Kind::Other) { fail(from, "Not a file: a pipe, a socket or a device"); return; }
    const size_t at = m_items.size();
    const bool top = parent == Top;
    m_items.push_back({parent, top ? from : from.filename(), top || info.kind == Kind::Dir ? to : fs::path(), info, Act::Copy});
    { std::lock_guard g(m_lock); m_progress.files = m_items.size(); m_progress.current = from; }
    const bool folder = info.kind == Kind::Dir, taken = there.kind != Kind::None;
    m_items[at].taken = taken;
    if (folder && (there.kind == Kind::Dir || !rename)) {
        m_items[at].act = there.kind == Kind::Dir ? Act::Merge : Act::Make;
        if (taken && there.kind != Kind::Dir) conflicts.push_back({at, from, to, info, there, false});
        children(at, from, to, there.kind == Kind::Dir, rename);
        return;
    }
    m_items[at].act = rename ? Act::Rename : info.kind == Kind::Link ? Act::Link : Act::Copy;
    if (!rename) { std::lock_guard g(m_lock); m_progress.totalBytes += info.size; }
    if (m_ntfs && info.compressed && !rename) ++losesCompression;
    if (!taken) return;
    if (resume && !rename && info.kind == there.kind && same(info, there)) { m_items[at].state = State::Already; return; }
    conflicts.push_back({at, from, to, info, there, !folder && there.kind != Kind::Dir});
}

bool Operation::plan() {
    { std::lock_guard g(m_lock); m_progress = {}; m_progress.phase = Phase::Looking; }
    const auto refuse = [this](std::string why) { refused = std::move(why); return false; };
    if (m_pairs.empty()) return refuse("Nothing to do");
    Error e;
    std::string looked;
    fs::path room;
    bool cross = false;
    for (const Pair &p : m_pairs) {
        if (control.cancelled()) return refuse("Canceled");
        const Info from = disk::look(p.from, e);
        if (resume && m_move && !e && from.kind == Kind::None && disk::look(p.to, e).kind != Kind::None) continue;          // this one had got there
        if (e || from.kind == Kind::None) { fail(p.from, e ? disk::explain(e) : "It is not there anymore"); continue; }
        const fs::path dir = p.to.parent_path();
        if (makeParents) { Error skip; fs::create_directories(dir, skip); }
        Error real;
        const fs::path target = fs::canonical(dir, real);
        if (real) return refuse(disk::utf8(dir) + ": " + disk::explain(real));
        if (looked != disk::utf8(target)) {
            looked = disk::utf8(target);
            if ((e = disk::writable(target))) return refuse("Nothing can be written in " + disk::utf8(dir) + ". " + disk::explain(e));
            m_ntfs = disk::ntfs(target);
        }
        if (from.kind == Kind::Dir) {
            const fs::path source = fs::canonical(p.from, real);
            if (!real && std::mismatch(source.begin(), source.end(), target.begin(), target.end()).first == source.end())
                return refuse("A folder cannot go inside itself: " + disk::utf8(p.from.filename()));
        }
        const Info in = disk::look(target, e), there = disk::look(p.to, e);
        if (e) return refuse(disk::utf8(p.to) + ": " + disk::explain(e));
        const bool rename = m_move && from.device == in.device && from.mount == in.mount;
        if (m_move && (e = disk::writable(p.from.parent_path())))
            return refuse("Nothing can be taken out of " + disk::utf8(p.from.parent_path()) + ": it can only be copied. " + disk::explain(e));
        // moving a disk's own folder would copy everything in it and then empty the disk
        if (m_move && from.kind == Kind::Dir && from.mount != disk::look(fs::canonical(p.from.parent_path(), real), e).mount)
            return refuse("A disk is mounted at " + disk::utf8(p.from) + ": it can be copied, not moved");
        fs::path to = p.to;
        bool twice = !m_places.insert(disk::utf8(p.to)).second;          // two files of the same name, from different folders
        if (sameFile(from, there)) {
            if (m_move) continue;          // it is where it was asked to be
            to = dir / freeName(dir, p.to.filename(), from.kind == Kind::Dir, true);
            twice = !m_places.insert(disk::utf8(to)).second;
            scan(Top, p.from, to, from, {}, false);
        } else {
            scan(Top, p.from, to, from, twice ? Info{} : there, rename);
        }
        if (twice && !m_items.empty()) for (size_t i = m_items.size(); i-- > 0;) if (m_items[i].parent == Top) { m_items[i].choice = Choice::Both; m_items[i].taken = true; break; }
        if (!rename && !(disk::shares(from.kind == Kind::Dir ? p.from : p.from.parent_path(), target))) { cross = true; room = target; }
    }
    if (control.cancelled()) return refuse("Canceled");
    if (m_items.empty()) return refuse(fails.empty() ? "They are already there" : fails.front().why);
    if (cross) {
        uint64_t need = 0;
        for (const Item &i : m_items) if (i.act == Act::Copy && i.state == State::Todo) need += std::min(i.info.used, i.info.size);
        const uint64_t have = disk::freeSpace(room, e);
        if (!e && need > have) {
            const auto gb = [](uint64_t n) { std::string s = std::to_string(double(n) / 1e9); return s.substr(0, s.find('.') + 2) + " GB"; };
            return refuse("There is not enough room: it needs " + gb(need) + " and " + gb(have) + " are free");
        }
    }
    std::lock_guard g(m_lock);
    m_progress.phase = Phase::Ready;
    m_progress.files = 0;
    m_progress.totalFiles = size_t(std::count_if(m_items.begin(), m_items.end(), [](const Item &i) { return i.act != Act::Make && i.act != Act::Merge; }));
    m_progress.current.clear();
    return true;
}

// the answers, turned into what each item does
bool Operation::decide() {
    for (const Conflict &c : conflicts) {
        Item &i = m_items[c.item];
        Choice x = c.choice;
        if (x == Choice::Newer) x = c.source.mtime > c.there.mtime + 2 * Second ? Choice::Replace : Choice::Skip;
        if (x == Choice::Replace && !c.replaceable) x = Choice::Skip;
        i.choice = x;
        if (x == Choice::Ask || x == Choice::Skip) i.state = State::Skipped;
    }
    // what is under a folder left out goes with it; parents come first in the list
    for (Item &i : m_items)
        if (i.parent != Top && (m_items[i.parent].state == State::Skipped)) i.state = State::Skipped;
    bool any = false;
    std::set<std::string> taken;
    for (Item &i : m_items) {
        if (i.parent != Top || i.state != State::Todo) continue;
        any = true;
        if (i.choice != Choice::Both) continue;
        const fs::path dir = i.to.parent_path();
        fs::path name = i.to.filename();
        do name = freeName(dir, name, i.info.kind == Kind::Dir, false); while (taken.contains(disk::utf8(dir / name)));
        i.to = dir / name;
        taken.insert(disk::utf8(i.to));
        i.taken = false;
        i.choice = Choice::Ask;
    }
    return any || std::any_of(m_items.begin(), m_items.end(), [](const Item &i) { return i.state == State::Todo || i.state == State::Already; });
}

std::vector<Pair> Operation::tops() const {
    std::vector<Pair> list;
    for (const Item &i : m_items) if (i.parent == Top) list.push_back({i.from, i.to});
    return list;
}

fs::path Operation::part(const fs::path &dir) { return dir / (Prefix + m_id + "-" + std::to_string(++m_parts) + ".part"); }

// folders, and what only changes place on its own disk: quick, one after another
void Operation::folders() {
    for (size_t n = 0; n < m_items.size() && control.go() && !m_halt; ++n) {
        Item &i = m_items[n];
        if (i.parent != Top) {
            const Item &p = m_items[i.parent];
            if (p.state == State::Failed) { i.state = State::Failed; continue; }          // told once, at the folder
            if (i.info.kind == Kind::Dir && i.state == State::Todo) i.to = p.to / (i.choice == Choice::Both ? freeName(p.to, i.from, true, false) : i.from);
        }
        if (i.state != State::Todo) continue;
        if (i.act == Act::Merge) { i.state = State::Done; continue; }
        if (i.act == Act::Make) {
            if (const Error e = disk::makeDir(i.to, i.info.mode)) { fail(n, e); continue; }
            i.state = State::Done;
            made.push_back({fromOf(n), i.to, true, 0, 0});
            continue;
        }
        if (i.act != Act::Rename) continue;
        one(n);
    }
}

// one file, link or change of place, in whatever thread
void Operation::one(size_t n) {
    Item &i = m_items[n];
    const fs::path from = fromOf(n);
    fs::path to = toOf(n);
    const fs::path dir = to.parent_path();
    { std::lock_guard g(m_lock); m_progress.current = from; }
    const bool replace = i.choice == Choice::Replace;
    if (i.choice == Choice::Both) to = dir / freeName(dir, to.filename(), i.info.kind == Kind::Dir, false);

    const auto place = [&](const fs::path &what) {
        for (int tries = 0;; ++tries) {
            const Error e = disk::rename(what, to, replace);
            if ((e != std::errc::file_exists) || i.choice != Choice::Both || tries > 50) return e;
            to = dir / freeName(dir, to.filename(), i.info.kind == Kind::Dir, false);          // two of ours wanted the same free name
        }
    };
    Error e;
    uint64_t counted = 0;
    if (i.act == Act::Rename) {
        e = place(from);
        // a read only folder does not even change place: its ".." is inside it
        if (e == std::errc::permission_denied && i.info.kind == Kind::Dir && disk::unlock(from, true)) { e = place(from); disk::unlock(e ? from : to, false, i.info.mode); }
    } else {
        fs::path piece = part(dir);
        bool changed = false;
        if (i.act == Act::Link) {
            e = disk::copyLink(from, piece);
        } else for (int tries = 0; tries < 2; ++tries) {
            m_bytes -= counted;
            counted = 0;
            e = disk::copyFile(from, piece, m_lanes.hold(), replace || m_flushEach, control, [&](uint64_t b) { counted += b; m_bytes += b; }, changed);
            if (e == std::errc::io_error && m_lanes.network && tries == 0) {          // a share that lost its connection comes back by itself
                std::this_thread::sleep_for(std::chrono::seconds(1));
                continue;
            }
            if (e || !changed || tries == 1) break;
            disk::removeFile(piece);          // written to meanwhile: once more, from the start
        }
        if (!e && changed) {
            if (m_move) { disk::removeFile(piece); i.state = State::Failed; fail(from, "A program is writing to it: it was left where it is"); return; }
            fail(from, "A program was writing to it: the copy may be incomplete");
        }
        if (!e && (e = place(piece))) disk::removeFile(piece);
        // it grew or shrank since it was counted
        if (!e) m_bytes += i.info.size - counted;
    }
    if (e) { m_bytes -= counted; fail(n, e); return; }
    i.to = to;
    i.state = State::Done;
    ++m_files;
    // many small files on a slow stick would all wait in memory, and the bar with them at the end
    if (m_lanes.max == 1 && m_lanes.slow && i.act != Act::Rename && (m_waiting += i.info.size + 16384) > 2 * m_lanes.hold()) { m_waiting = 0; disk::flushAll(dir); }
    Error skip;
    const Info there = i.act == Act::Rename ? Info{} : disk::look(to, skip);
    std::lock_guard g(m_lock);
    if (replace) ++replaced;
    if (!m_move && !replace) made.push_back({from, to, false, there.size, there.mtime});          // one that took another's place has no way back
}

void Operation::copies() {
    for (size_t n = 0; n < m_items.size(); ++n) {
        Item &i = m_items[n];
        if (i.parent != Top && m_items[i.parent].state == State::Failed) i.state = State::Failed;
        if (i.state == State::Already) { m_bytes += i.info.size; ++m_files; }
        if (i.state == State::Todo && (i.act == Act::Copy || i.act == Act::Link)) m_queue.push_back(n);
    }
    if (m_queue.empty()) return;
    std::atomic<size_t> next{0};
    std::atomic<int> allowed{fixedLanes ? fixedLanes : m_lanes.start}, running{0};
    std::mutex lock;
    std::condition_variable wake;
    const auto work = [&](int me) {
        while (!m_halt && control.go()) {
            if (me >= allowed) {          // one too many for this disk, for now
                std::unique_lock l(lock);
                wake.wait_for(l, std::chrono::milliseconds(200), [&] { return me < allowed || next >= m_queue.size() || m_halt; });
                if (next >= m_queue.size()) break;
                continue;
            }
            const size_t at = next++;
            if (at >= m_queue.size()) break;
            one(m_queue[at]);
        }
        --running;
        wake.notify_all();
    };
    std::vector<std::thread> threads;
    const int most = int(std::min<size_t>(size_t(fixedLanes ? fixedLanes : m_lanes.max), m_queue.size()));
    const auto grow = [&] { while (int(threads.size()) < std::min<int>(most, allowed)) { ++running; threads.emplace_back(work, int(threads.size())); } };
    allowed = std::min<int>(allowed, most);
    grow();

    // More at a time only while it pays: twice as many must move at least a tenth more, or it goes back and stays there a while.
    const auto worth = [this] { return double(m_bytes) + double(m_files) * double(PerFile); };
    double best = 0, smooth = 0, plain = 0, from = worth(), last = from, lastBytes = double(m_bytes);
    int bestLanes = allowed;
    bool climbing = !fixedLanes;
    auto since = Clock::now(), tick = since, settled = since;
    while (running > 0) {
        { std::unique_lock l(lock); wake.wait_for(l, std::chrono::milliseconds(200), [&] { return running == 0; }); }
        const auto now = Clock::now();
        const double dt = std::chrono::duration<double>(now - tick).count();
        if (control.paused()) { tick = since = now; from = last = worth(); lastBytes = double(m_bytes); continue; }
        if (dt < 0.15) continue;
        const double w = worth(), b = double(m_bytes), k = std::min(1.0, dt / 3);
        const double speed = std::max(0.0, (w - last) / dt), bytes = std::max(0.0, (b - lastBytes) / dt);
        smooth = smooth == 0 ? speed : smooth + (speed - smooth) * k;
        plain = plain == 0 ? bytes : plain + (bytes - plain) * k;
        last = w; lastBytes = b; tick = now;
        {
            std::lock_guard g(m_lock);
            const double all = double(m_progress.totalBytes) + double(m_progress.totalFiles) * double(PerFile);
            m_progress.speed = plain;
            m_progress.left = smooth > 1 ? std::max(0.0, all - w) / smooth : -1;
            m_progress.lanes = allowed;
        }
        const double spent = std::chrono::duration<double>(now - since).count();
        if (climbing && spent >= 0.8) {
            const double rate = (w - from) / spent;
            if (rate > best * 1.1) {
                best = rate;
                bestLanes = allowed;
                if (allowed < most) allowed = std::min(most, allowed * 2); else climbing = false;
            } else {
                allowed = bestLanes;
                climbing = false;
            }
            settled = since = now;
            from = w;
            grow();
            wake.notify_all();
        } else if (!climbing && !fixedLanes && now - settled > std::chrono::seconds(12)) {          // the files ahead may be of another kind
            climbing = true;
            best = 0;
            since = now;
            from = w;
        }
    }
    for (std::thread &t : threads) t.join();
}

// dates and permissions of the folders made, from the inside out, and everything on the disk
void Operation::finish() {
    for (size_t n = m_items.size(); n-- > 0;) {
        const Item &i = m_items[n];
        if (i.act == Act::Make && i.state == State::Done) disk::likeDir(fromOf(n), i.info, i.to);
    }
    if (m_queue.empty() && !std::any_of(m_items.begin(), m_items.end(), [](const Item &i) { return i.state == State::Already; })) return;
    if (control.cancelled() || (!m_move && !m_lanes.slow)) return;          // this machine's own disk writes it by itself in a moment
    { std::lock_guard g(m_lock); m_progress.phase = Phase::Flushing; m_progress.current.clear(); }
    std::set<uint64_t> flushed;
    for (const Item &i : m_items) {
        if (i.parent != Top || i.state == State::Skipped || i.act == Act::Rename) continue;
        Error e;
        const fs::path dir = i.to.parent_path();
        if (!flushed.insert(disk::look(dir, e).mount).second) continue;
        if ((e = disk::flushAll(dir)) && stopped.empty()) stopped = disk::explain(e);          // then nothing is removed
    }
}

// the source of a move to another disk: only what arrived, only if it is still what was copied
void Operation::remove() {
    { std::lock_guard g(m_lock); m_progress.phase = Phase::Removing; }
    for (size_t n = 0; n < m_items.size(); ++n) {
        Item &i = m_items[n];
        if ((i.act != Act::Copy && i.act != Act::Link) || (i.state != State::Done && i.state != State::Already)) continue;
        const fs::path from = fromOf(n);
        Error e;
        const Info now = disk::look(from, e);
        bool ok = !e && now.kind == i.info.kind && now.size == i.info.size && now.inode == i.info.inode;
        // Another date is not yet a change: a share puts its own on a file just written. Of an earlier try nothing is known but size
        // and date. In both what is inside decides.
        if (ok && i.act == Act::Copy && (i.state == State::Already || now.mtime != i.info.mtime)) ok = disk::sameContent(from, toOf(n), control);
        if (control.cancelled()) return;
        if (!ok) { fail(from, "It changed after it was copied: it was left where it is, and the copy too"); i.state = State::Failed; continue; }
        e = disk::removeFile(from);
        if (e == std::errc::permission_denied && i.parent != Top && disk::unlock(fromOf(i.parent), true)) e = disk::removeFile(from);
        if (e) { fail(from, "Copied, but it could not be taken out of here. " + disk::explain(e)); i.state = State::Failed; }
    }
}

void Operation::run() {
    if (!decide()) { std::lock_guard g(m_lock); m_progress.phase = Phase::Done; }
    else {
        { std::lock_guard g(m_lock); m_progress.phase = Phase::Working; }
        if (!journal.empty()) {
            std::string text = std::string("barch-copy 1\nmove ") + (m_move ? "1" : "0") + "\n";
            const auto quoted = [](const fs::path &p) {
                std::string s;
                for (const char c : disk::utf8(p)) if (c == '%') s += "%25"; else if (c == '\n') s += "%0A"; else if (c == '\t') s += "%09"; else s += c;
                return s;
            };
            for (const Item &i : m_items) if (i.parent == Top && i.state != State::Skipped) text += "pair " + quoted(i.from) + "\t" + quoted(i.to) + "\n";
            Error e;
            fs::create_directories(journal, e);
            if (m_note.take(journal / (m_id + ".job"), true)) m_note.write(text);
        }
        // the slower of the two ends sets how many go at a time
        for (const Item &i : m_items) {
            if (i.parent != Top || i.act == Act::Rename || i.state == State::Skipped) continue;
            const Lanes a = disk::lanes(i.from), b = disk::lanes(i.to.parent_path());
            m_lanes = {std::min(a.start, b.start), std::min(a.max, b.max), a.network || b.network, a.removable || b.removable, b.slow};
#ifdef _WIN32
            m_flushEach = m_move;          // there is no flushing them all at the end
#else
            m_flushEach = m_move && b.network;
#endif
            break;
        }
        folders();
        if (!control.cancelled() && !m_halt) copies();
        finish();
        if (m_move && !control.cancelled() && stopped.empty()) remove();
        if (m_move) {
            // folders left empty behind, from the inside out; one that still has something stays, and that was already told
            for (size_t n = m_items.size(); n-- > 0;) {
                const Item &i = m_items[n];
                if ((i.act != Act::Make && i.act != Act::Merge) || i.state != State::Done || control.cancelled() || !stopped.empty()) continue;
                const fs::path dir = fromOf(n);
                Error e = disk::removeDir(dir);
                if (e == std::errc::permission_denied && i.parent != Top && disk::unlock(fromOf(i.parent), true)) e = disk::removeDir(dir);
                if (e) { Error skip; if (disk::look(dir, skip).mode != i.info.mode) disk::unlock(dir, false, i.info.mode); }
                if (e && e != std::errc::directory_not_empty && e != std::errc::file_exists) fail(dir, disk::explain(e));
            }
            // what to take back: the outermost thing of each that is new there
            for (size_t n = 0; n < m_items.size(); ++n) {
                const Item &i = m_items[n];
                if (i.act == Act::Merge || i.choice == Choice::Replace || (i.state != State::Done && i.state != State::Already)) continue;
                if (i.parent != Top && m_items[i.parent].act == Act::Make) continue;
                moved.push_back({fromOf(n), toOf(n)});
            }
        }
    }
    for (const Item &i : m_items) if (i.act != Act::Make && i.act != Act::Merge) {
        if (i.state == State::Skipped) ++skipped;
        else if (i.state == State::Done || i.state == State::Already) ++done;
    }
    m_note.drop(true);
    std::lock_guard g(m_lock);
    m_progress.phase = Phase::Done;
}

Progress Operation::progress() const {
    std::lock_guard g(m_lock);
    Progress p = m_progress;
    if (p.phase == Phase::Looking || p.phase == Phase::Ready) return p;
    p.bytes = std::min<uint64_t>(m_bytes, p.totalBytes);
    p.files = m_files;
    return p;
}

std::vector<Fail> undoCopy(const std::vector<Made> &made, Control &c, size_t &removed) {
    std::vector<Fail> fails;
    removed = 0;
    std::vector<const Made *> dirs;
    for (const Made &m : made) {
        if (!c.go()) return fails;
        if (m.dir) { dirs.push_back(&m); continue; }
        Error e;
        const Info there = disk::look(m.to, e), source = disk::look(m.from, e);
        if (there.kind == Kind::None) continue;
        if (there.kind == Kind::Dir || there.size != m.size || !sameDate(there.mtime, m.mtime)) { fails.push_back({m.to, "It was changed since: it stays"}); continue; }
        if (source.kind != there.kind || source.size != there.size) { fails.push_back({m.to, "The original is gone or changed: the copy stays"}); continue; }
        e = disk::removeFile(m.to);
        if (e == std::errc::permission_denied && disk::unlock(m.to.parent_path(), true)) e = disk::removeFile(m.to);
        if (e) fails.push_back({m.to, disk::explain(e)}); else ++removed;
    }
    // folders first in the list, their insides after: backwards
    for (auto it = dirs.rbegin(); it != dirs.rend(); ++it) {
        Error e = disk::removeDir((*it)->to);
        if (e == std::errc::permission_denied && it + 1 != dirs.rend() && disk::unlock((*it)->to.parent_path(), true)) e = disk::removeDir((*it)->to);
        if (!e) ++removed;
    }
    return fails;
}

std::vector<Cut> cutShort(const fs::path &journal) {
    std::vector<Cut> list;
    Error e;
    for (const fs::path &n : disk::names(journal, e)) {
        if (n.extension() != ".job") continue;
        disk::Held h;
        if (!h.take(journal / n, false)) continue;          // its process is alive
        const std::string text = h.read();
        h.drop(false);
        Cut cut{journal / n, false, {}};
        const auto plain = [](const std::string &s) {
            std::string out;
            for (size_t i = 0; i < s.size(); ++i)
                if (s[i] == '%' && i + 2 < s.size()) { out += s.compare(i, 3, "%25") == 0 ? '%' : s.compare(i, 3, "%0A") == 0 ? '\n' : '\t'; i += 2; } else out += s[i];
            return disk::fromUtf8(out);
        };
        for (size_t at = 0; at < text.size();) {
            const size_t end = std::min(text.find('\n', at), text.size());
            const std::string line = text.substr(at, end - at);
            at = end + 1;
            const size_t tab = line.find('\t');
            if (line == "move 1") cut.move = true;
            else if (line.starts_with("pair ") && tab != std::string::npos) cut.pairs.push_back({plain(line.substr(5, tab - 5)), plain(line.substr(tab + 1))});
        }
        if (cut.pairs.empty()) { disk::removeFile(cut.note); continue; }          // it had not begun
        list.push_back(std::move(cut));
    }
    return list;
}

void forget(const Cut &cut) {
    const std::string mark = Prefix + disk::utf8(cut.note.stem()) + "-";          // only this one's pieces
    const std::function<void(const fs::path &, const fs::path &)> clean = [&](const fs::path &source, const fs::path &dir) {
        Error e;
        for (const fs::path &n : disk::names(dir, e)) if (disk::utf8(n).starts_with(mark)) disk::removeFile(dir / n);
        if (source.empty()) return;
        for (const fs::path &n : disk::names(source, e)) {
            Error skip;
            if (disk::look(source / n, skip).kind == Kind::Dir && disk::look(dir / n, skip).kind == Kind::Dir) clean(source / n, dir / n);
        }
    };
    std::set<std::string> done;
    for (const Pair &p : cut.pairs) {
        if (done.insert(disk::utf8(p.to.parent_path())).second) clean({}, p.to.parent_path());
        Error e;
        if (disk::look(p.to, e).kind == Kind::Dir && disk::look(p.from, e).kind == Kind::Dir) clean(p.from, p.to);
    }
    disk::removeFile(cut.note);
}

}  // namespace engine
