// The collector's events as Windows notifications: which are new, and what each says. Pure: covered by tests.
#pragma once
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace notices {

struct Event {
    int64_t ts = 0;
    std::string source, name;
    std::map<std::string, std::string> data;

    std::string key() const {
        std::string k = source + '|' + name;
        for (const auto &[f, v] : data) k += '|' + f + '=' + v;
        return k;
    }
};

struct Notice {
    std::string title, body;
    bool operator==(const Notice &) const = default;
};

// What was already said: the newest second, and what happened in it (two sources may share one).
// `known` false: nothing was ever read, so the first look only learns.
struct Seen {
    bool known = false;
    int64_t ts = 0;
    std::set<std::string> keys;

    std::vector<Event> take(std::vector<Event> events) {          // in any order; the new ones, oldest first
        std::vector<Event> fresh;
        std::map<int64_t, std::vector<Event>> byTime;
        for (auto &e : events) byTime[e.ts].push_back(std::move(e));
        for (auto &[t, list] : byTime) {
            if (t < ts) continue;
            if (t > ts) {
                ts = t;
                keys.clear();
            }
            for (auto &e : list)
                if (keys.insert(e.key()).second && known) fresh.push_back(std::move(e));
        }
        known = true;
        return fresh;
    }
};

// Three misses in a row, said once; and once when it is back
struct Outage {
    int misses = 0;
    bool said = false;
    bool missed() {
        if (said || ++misses < 3) return false;
        return said = true;
    }
    bool answered() {
        const bool back = said;
        misses = 0;
        said = false;
        return back;
    }
};

inline Notice notice(const Event &e) {
    const auto f = [&](const char *k) {
        const auto it = e.data.find(k);
        return it == e.data.end() ? std::string() : it->second;
    };
    const bool one = f("count") == "1";
    const std::string fw = "Firewall " + f("site");
    if (e.name == "nas.down") return {"NAS is not answering", f("error")};
    if (e.name == "nas.up") return {"NAS is back", "Unraid answers again."};
    if (e.name == "nas.auth") return {"NAS refused the API key", "Not tried again for an hour."};
    if (e.name == "nas.array") return {f("state") == "STARTED" ? "NAS array started" : "NAS array: " + f("state"), f("previous").empty() ? "" : "It was " + f("previous") + "."};
    if (e.name == "nas.disk") return {one ? "NAS disk problem" : "NAS disk problems", f("names")};
    if (e.name == "nas.containers") return {one ? "NAS container down" : "NAS containers down", f("names")};
    if (e.name == "nas.alert") return {f("importance") == "ALERT" ? "Unraid alert" : "Unraid warning", f("text")};
    if (e.name == "cert.expiring") return {one ? "Certificate needs attention" : "Certificates need attention", f("hosts") + (f("days").empty() || f("days") == "0" ? "" : " (" + f("days") + " days left)")};
    if (e.name == "fw.down") return {fw + " is not answering", f("error")};
    if (e.name == "fw.up") return {fw + " is back", "It answers again."};
    if (e.name == "fw.auth") return {fw + " refused the API key", "Not tried again for an hour."};
    if (e.name == "fw.boot") return {fw + " rebooted", "Up for " + f("uptime") + "."};
    if (e.name == "fw.gateway") return {fw + (f("ok") == "yes" ? ": gateway is back" : ": gateway down"), f("name") + ": " + f("status")};
    if (e.name == "fw.interface") return {fw + (f("up") == "yes" ? ": interface is back" : ": interface down"), f("name") + ": " + f("status")};
    if (e.name == "fw.ipsec") return {fw + (f("up") == "yes" ? ": tunnel is back" : ": tunnel down"), f("name")};
    if (e.name == "fw.dnsbl") return {fw + (f("ok") == "yes" ? ": DNSBL blocks again" : ": DNSBL is not blocking"), f("ok") == "yes" ? "" : "pfBlockerNG stopped or off."};
    if (e.name == "fw.client") {
        const std::string host = f("hostname") == "sem nome" ? "no name" : f("hostname");          // pfsense.py's word
        return {"New device on " + f("if") + " (" + f("site") + ")", host + ", " + f("ip") + ", " + f("mac")};
    }
    return {e.name, f("text")};
}

// a burst is one notification
inline std::vector<Notice> notify(const std::vector<Event> &events) {
    constexpr size_t kMost = 4;
    std::vector<Notice> out;
    if (events.size() > kMost) return {{std::to_string(events.size()) + " new events", "The newest: " + notice(events.back()).title + ". See History in BArch Control."}};
    for (const auto &e : events) out.push_back(notice(e));
    return out;
}

}  // namespace notices
