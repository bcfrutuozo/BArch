// The other apps' tray icons (Windows 11): a new one shows on the taskbar instead of in the hidden menu, and an app
// that came back from an update at another path (WindowsApps\Name_<version>_..., Discord's app-<version>) takes the
// place, and the shown or hidden state, of its old entry. Pure: covered by tests; main.cpp reads and writes them.
//
// HKCU\Control Panel\NotifyIconSettings has one key per icon, named by an id Explorer derives from the path:
// ExecutablePath (a known folder's {GUID} for its prefix), IsPromoted (1 = on the taskbar, applied live) and,
// on the parent, UIOrderList, the ids left to right as little-endian uint64, which Explorer reads only as it starts.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cwctype>
#include <set>
#include <string>
#include <vector>

namespace traykeep {

struct Entry {
    uint64_t id = 0;
    std::wstring path;          // ExecutablePath as stored
    bool promoted = false;
    bool exists = true;         // the executable is still on disk (true when unknown)
};

// what is remembered of each app across its versions, left to right: its identity() and whether it is shown. It
// outlives the app's keys, so a version that comes back after Explorer (or the uninstaller) dropped the old key, or
// while nothing was watching, still gets its place and state.
struct App {
    std::wstring identity;
    bool promoted = true;
    bool operator==(const App &o) const { return identity == o.identity && promoted == o.promoted; }
};

struct Plan {
    std::vector<std::pair<uint64_t, bool>> promote;    // IsPromoted to write
    std::vector<uint64_t> remove;                       // stale keys of an older version, gone from disk
    std::vector<uint64_t> order;                        // UIOrderList to write, when orderChanged
    std::vector<std::pair<uint64_t, uint64_t>> moved;   // new id, the old one whose place it took
    std::vector<uint64_t> restored;                     // new ids put back where the remembered app stood
    bool orderChanged = false;
};

inline bool isHex(wchar_t c) { return (c >= L'0' && c <= L'9') || (c >= L'a' && c <= L'f'); }

// the path without what changes from one version to the next: case, every dotted number (1.0.9271, 2.2647.101.0)
// and a DriverStore folder's hash (nv_dispi.inf_amd64_<16 hex>)
inline std::wstring identity(std::wstring path) {
    for (auto &c : path) c = static_cast<wchar_t>(std::towlower(c));
    std::wstring out;
    size_t start = 0;
    while (start <= path.size()) {
        size_t end = path.find(L'\\', start);
        if (end == std::wstring::npos) end = path.size();
        std::wstring seg = path.substr(start, end - start);
        const size_t inf = seg.find(L".inf_");
        if (inf != std::wstring::npos && seg.size() >= 17 && seg[seg.size() - 17] == L'_' &&
            std::all_of(seg.end() - 16, seg.end(), isHex))
            seg.erase(seg.size() - 17);
        std::wstring s;
        for (size_t i = 0; i < seg.size();) {
            size_t j = i;
            while (j < seg.size() && std::iswdigit(seg[j])) ++j;
            if (j > i) {
                size_t k = j, dots = 0;
                while (k + 1 < seg.size() && seg[k] == L'.' && std::iswdigit(seg[k + 1])) {
                    ++k;
                    while (k < seg.size() && std::iswdigit(seg[k])) ++k;
                    ++dots;
                }
                if (dots) {
                    s += L'#';
                    i = k;
                } else {
                    s.append(seg, i, j - i);
                    i = j;
                }
            } else {
                s += seg[i++];
            }
        }
        out += s;
        if (end == path.size()) break;
        out += L'\\';
        start = end + 1;
    }
    return out;
}

inline std::vector<uint64_t> decode(const std::vector<uint8_t> &b) {
    std::vector<uint64_t> ids;
    for (size_t i = 0; i + 8 <= b.size(); i += 8) {
        uint64_t v = 0;
        for (int k = 7; k >= 0; --k) v = (v << 8) | b[i + k];
        ids.push_back(v);
    }
    return ids;
}

inline std::vector<uint8_t> encode(const std::vector<uint64_t> &ids) {
    std::vector<uint8_t> b;
    for (uint64_t v : ids)
        for (int k = 0; k < 8; ++k) b.push_back(static_cast<uint8_t>(v >> (8 * k)));
    return b;
}

inline bool samePath(const std::wstring &a, const std::wstring &b) {
    return a.size() == b.size() &&
           std::equal(a.begin(), a.end(), b.begin(), [](wchar_t x, wchar_t y) { return std::towlower(x) == std::towlower(y); });
}

// what to do about the entries that are not in known (seen before); memory: what remember() returned last time
inline Plan plan(const std::vector<Entry> &entries, const std::set<uint64_t> &known, const std::vector<uint64_t> &order,
                 const std::vector<App> &memory = {}) {
    Plan p;
    p.order = order;
    auto pos = [&p](uint64_t id) {
        const auto it = std::find(p.order.begin(), p.order.end(), id);
        return it == p.order.end() ? p.order.size() + 1 : static_cast<size_t>(it - p.order.begin());
    };
    std::set<uint64_t> removed;
    for (const Entry &e : entries) {
        if (known.count(e.id)) continue;
        // its older versions: known entries of the same app at another path
        std::vector<const Entry *> olds;
        const std::wstring me = identity(e.path);
        for (const Entry &o : entries)
            if (o.id != e.id && known.count(o.id) && !removed.count(o.id) && !samePath(o.path, e.path) && identity(o.path) == me)
                olds.push_back(&o);
        if (olds.empty()) {
            // no older key to take over: what is remembered of the app, when no other icon of it is here
            const auto mem = std::find_if(memory.begin(), memory.end(), [&me](const App &a) { return a.identity == me; });
            const bool alone = std::none_of(entries.begin(), entries.end(), [&](const Entry &o) {
                return o.id != e.id && !removed.count(o.id) && identity(o.path) == me;
            });
            if (mem == memory.end() || !alone) {
                if (!e.promoted) p.promote.emplace_back(e.id, true);
                continue;
            }
            if (e.promoted != mem->promoted) p.promote.emplace_back(e.id, mem->promoted);
            // right after the nearest app remembered to its left that has an icon in the list, else before the
            // nearest to its right, else first
            auto firstOf = [&](const std::wstring &ident) {
                for (auto it = p.order.begin(); it != p.order.end(); ++it) {
                    if (*it == e.id) continue;
                    for (const Entry &o : entries)
                        if (o.id == *it && !removed.count(o.id) && identity(o.path) == ident) return it - p.order.begin();
                }
                return std::ptrdiff_t(-1);
            };
            const auto before = p.order;
            p.order.erase(std::remove(p.order.begin(), p.order.end(), e.id), p.order.end());
            std::ptrdiff_t at = -1;
            for (auto m = std::make_reverse_iterator(mem); m != memory.rend() && at < 0; ++m)
                if (const auto i = firstOf(m->identity); i >= 0) at = i + 1;
            for (auto m = mem + 1; m != memory.end() && at < 0; ++m) at = firstOf(m->identity);
            p.order.insert(p.order.begin() + std::max<std::ptrdiff_t>(at, 0), e.id);
            if (p.order != before) p.orderChanged = true;
            p.restored.push_back(e.id);
            continue;
        }
        std::sort(olds.begin(), olds.end(), [&pos](const Entry *a, const Entry *b) { return pos(a->id) < pos(b->id); });
        const Entry &old = *olds.front();
        if (e.promoted != old.promoted) p.promote.emplace_back(e.id, old.promoted);
        if (pos(old.id) < p.order.size()) {
            p.order.erase(std::remove(p.order.begin(), p.order.end(), e.id), p.order.end());
            const auto at = std::find(p.order.begin(), p.order.end(), old.id);
            if (old.exists) p.order.insert(at + 1, e.id);
            else *at = e.id;
            p.orderChanged = true;
            p.moved.emplace_back(e.id, old.id);
        }
        for (const Entry *o : olds) {
            if (o->exists) continue;
            p.remove.push_back(o->id);
            removed.insert(o->id);
            const auto before = p.order.size();
            p.order.erase(std::remove(p.order.begin(), p.order.end(), o->id), p.order.end());
            if (p.order.size() != before) p.orderChanged = true;
        }
    }
    return p;
}

// the memory after this pass: the apps with an icon now, in the list's order (the first icon of each, then those not
// in the list), and each remembered app without an icon now kept right after the one it followed
inline std::vector<App> remember(const std::vector<Entry> &entries, const std::vector<uint64_t> &order, const std::vector<App> &memory) {
    std::vector<App> now;
    auto add = [&now](const Entry &e) {
        const std::wstring me = identity(e.path);
        if (std::none_of(now.begin(), now.end(), [&me](const App &a) { return a.identity == me; })) now.push_back({me, e.promoted});
    };
    for (uint64_t id : order)
        for (const Entry &e : entries)
            if (e.id == id) add(e);
    for (const Entry &e : entries)
        if (std::find(order.begin(), order.end(), e.id) == order.end()) add(e);
    size_t at = 0;
    for (const App &m : memory) {
        const auto it = std::find_if(now.begin(), now.end(), [&m](const App &a) { return a.identity == m.identity; });
        if (it != now.end()) {
            at = static_cast<size_t>(it - now.begin()) + 1;
        } else {
            now.insert(now.begin() + static_cast<std::ptrdiff_t>(at), m);
            ++at;
        }
    }
    return now;
}

}  // namespace traykeep
