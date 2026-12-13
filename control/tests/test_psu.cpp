// The PSU's decoding and request gate, with the frames of agent/tests/test_psu.py.
#include "psu.h"

#include <cmath>
#include <cstdio>
#include <deque>
#include <functional>

static int failures = 0;
#define CHECK(x) \
    do { if (!(x)) { failures++; std::printf("%s:%d: %s\n", __FILE__, __LINE__, #x); } } while (0)

static bool throws(const std::function<void()> &f) {
    try {
        f();
    } catch (const psu::Error &) {
        return true;
    }
    return false;
}

using Bytes = std::vector<uint8_t>;

static Bytes unhex(const std::string &s) {
    Bytes b;
    for (size_t i = 0; i + 1 < s.size(); i += 2) b.push_back(static_cast<uint8_t>(std::stoi(s.substr(i, 2), nullptr, 16)));
    return b;
}

static const std::string kIdle = "16f034e014e002e002e002e002e002e002e000e000e000e000e000e000e02b086cea1e00001006d385caaac9";

static Bytes padded(const std::string &h, size_t n = 64) {
    Bytes b = unhex(h);
    b.resize(n);
    return b;
}

static psu::Raw raw(const std::array<double, 6> &c1) {
    psu::Raw r;
    r.telemetry = padded(kIdle, 62);
    for (size_t i = 0; i < 6; i++) {
        const int w = static_cast<int>(std::lround(c1[i] * 16)) | 0xE000;
        r.telemetry[6 + i * 2] = static_cast<uint8_t>(w & 0xFF);
        r.telemetry[7 + i * 2] = static_cast<uint8_t>(w >> 8);
    }
    r.safeguard.resize(42);
    r.flags.resize(18);
    return r;
}

struct Fake : hid::Device {
    std::deque<Bytes> replies;
    Bytes sent;
    bool drained = false;
    void write(std::span<const uint8_t, hid::kReport> r) override { sent.assign(r.begin(), r.end()); }
    std::optional<Bytes> read(int) override {
        if (replies.empty()) return std::nullopt;
        Bytes b = replies.front();
        replies.pop_front();
        return b;
    }
    void drain() override { drained = true; }
    Bytes feature(std::span<const uint8_t, hid::kReport>) override { return {}; }
};

// one connector carrying these wires; the other idle
static psu::Snapshot snap(double max, double spread, double avg, double temp = 40) {
    psu::Snapshot s;
    s.model = "MPG Ai1300TS";
    s.temp = temp;
    s.connectors[0] = {1, {}, avg, max, spread, 0, 3, true, std::nullopt};
    s.connectors[1].n = 2;
    return s;
}

static void watch() {
    {   // one sample over the rating is a load step; two in a row are said, once, until it clears
        psu::Watch w;
        CHECK(w.sample(snap(9.8, 1, 8)).empty());
        const auto a = w.sample(snap(9.8, 1, 8));
        CHECK(a.size() == 1 && a[0].title == "GPU power connector 1" && a[0].body.find("Wire 3 carries 9.8 A") == 0);
        CHECK(w.sample(snap(9.8, 1, 8)).empty());
        CHECK(w.sample(snap(9.2, 1, 8)).empty());          // under the rating, not yet cleared (half an amp under)
        CHECK(w.sample(snap(9.8, 1, 8)).empty());
        CHECK(w.sample(snap(8.5, 1, 8)).empty());          // cleared
        CHECK(w.sample(snap(9.8, 1, 8)).empty());
        CHECK(w.sample(snap(9.8, 1, 8)).size() == 1);
    }
    {   // the alarm says it louder, once: over is not said besides
        psu::Watch w;
        w.sample(snap(11, 1, 8));
        const auto a = w.sample(snap(11, 1, 8));
        CHECK(a.size() == 1 && a[0].body.find("11.0 A") != std::string::npos);
    }
    {   // uneven wires, only under load
        psu::Watch w;
        w.sample(snap(6, 3.5, 2));
        CHECK(w.sample(snap(6, 3.5, 2)).empty());
        w.sample(snap(7, 3.5, 4));
        const auto a = w.sample(snap(7, 3.5, 4));
        CHECK(a.size() == 1 && a[0].body.find("Uneven current: 3.5 A") == 0);
    }
    {   // Safeguard+ and the protection flags: when they appear
        psu::Watch w;
        auto s = snap(5, 0.5, 5);
        s.connectors[0].safeguard = 0;
        CHECK(w.sample(s).empty());
        s.connectors[0].safeguard = 2;
        auto a = w.sample(s);
        CHECK(a.size() == 1 && a[0].title == "Power supply protection" && a[0].body.find("connector 1: uneven wires") != std::string::npos);
        CHECK(a[0].urgent && a[0].body.find("in about 180 s") != std::string::npos);
        CHECK(w.sample(s).empty());
        s.flags = {"over power"};
        a = w.sample(s);
        CHECK(a.size() == 1 && a[0].title == "Power supply protection triggered" && a[0].body == "over power.");
        CHECK(w.sample(s).empty());
    }
    {   // heat: above 70, again only after it went under 60
        psu::Watch w;
        const auto hot = w.sample(snap(5, 0.5, 5, 72));
        CHECK(hot.size() == 1 && !hot[0].urgent);
        CHECK(w.sample(snap(5, 0.5, 5, 65)).empty());
        CHECK(w.sample(snap(5, 0.5, 5, 72)).empty());
        w.sample(snap(5, 0.5, 5, 55));
        CHECK(w.sample(snap(5, 0.5, 5, 71)).size() == 1);
    }
    {   // silence: never for a PC without one; after three misses once; and when it is back
        psu::Watch none;
        for (int i = 0; i < 5; i++) CHECK(!none.missed("gone"));
        psu::Watch w;
        w.sample(snap(5, 0.5, 5));
        CHECK(!w.missed("gone") && !w.missed("gone"));
        const auto a = w.missed("gone");
        CHECK(a && a->title == "Power supply stopped answering");
        CHECK(!w.missed("gone"));
        const auto back = w.sample(snap(5, 0.5, 5));
        CHECK(back.size() == 1 && back[0].title == "Power supply answers again");
    }
}

int main() {
    {   // the reference frame
        psu::Raw r;
        r.telemetry = unhex(kIdle);
        const auto s = psu::summarize(r);
        CHECK(s.outW == 86 && s.eff == 77.5 && s.temp == 30 && s.fan == 0);
        CHECK(s.v12.amps == 5.5 && s.v5.amps == 3.25 && s.v33.amps == 1.25);
        CHECK(std::abs(s.v12.volts - 12.094) < 0.001);
        for (double p : s.connectors[0].pins) CHECK(p == 0.125);
        CHECK(!s.connectors[1].inUse);
        CHECK(s.inW && std::abs(*s.inW - 111) < 0.5);
        CHECK(std::abs(s.v12.volts * s.v12.amps + s.v5.volts * s.v5.amps + s.v33.volts * s.v33.amps - s.outW) < 2);
        CHECK(!s.connectors[0].safeguard && s.flags.empty() && s.problems.empty());
    }
    {   // the PSU's own limits
        auto r = raw({});
        r.config = unhex("01c0e058e01414b4");
        const auto c = psu::summarize(r).config;
        CHECK(c && c->enabled && c->wireA == 12.0 && c->unevenA == 5.5 && c->wireS == 20 && c->unevenS == 20 && c->cutoffS == 180);
        r.config[0] = 0;
        CHECK(psu::summarize(r).problems.size() == 1);
    }
    for (const Bytes &t : {Bytes{}, unhex(kIdle.substr(0, 60)), Bytes(44)})      // an error, not zeros
        CHECK(throws([&] { psu::Raw r; r.telemetry = t; psu::summarize(r); }));
    {   // problems
        CHECK(psu::summarize(raw({8, 8, 8, 8, 8, 8})).problems.empty());
        const auto over = psu::summarize(raw({8, 9.75, 8, 8, 8, 8})).problems;
        CHECK(over.size() == 1 && over[0].find("wire 2") != std::string::npos);
        const auto uneven = psu::summarize(raw({5, 5, 5, 5, 5, 1.5})).problems;
        CHECK(uneven.size() == 1 && uneven[0].find("coolest") != std::string::npos);
        CHECK(psu::summarize(raw({4, 0.1, 0.1, 0.1, 0.1, 0.1})).problems.empty());          // idle noise
        auto r = raw({});
        r.safeguard[21] = 2;
        r.flags[17] = r.flags[3] = 1;
        const auto s = psu::summarize(r);
        CHECK(s.connectors[0].safeguard == 0 && s.connectors[1].safeguard == 2);
        CHECK(s.flags == (std::vector<std::string>{"OCP connector 1 wire 1", "fan failure"}));
    }
    {   // what counts as a reply
        const auto ok = padded("51e0" + kIdle);
        const auto a = psu::accept(psu::kTelemetry, ok);
        CHECK(a && Bytes(a->begin(), a->begin() + 44) == unhex(kIdle));
        CHECK(!psu::accept(psu::kTelemetry, padded("51c1")));
        CHECK(throws([] { psu::accept(psu::kTelemetry, padded("51e0fe")); }));
        CHECK(throws([] { psu::accept(psu::kHandshake, padded("fa51fe01")); }));
        CHECK(throws([&] { psu::accept(psu::kTelemetry, std::span(ok).first(20)); }));
        auto fe = ok;
        fe[2] = 0xFE;                       // the low byte of real data is not a refusal
        CHECK(psu::accept(psu::kTelemetry, fe).has_value());
    }
    {   // only reads and the handshake go out; foreign replies are skipped; silence is an error
        for (const psu::Request bad : {psu::Request{0x50, 0xC0, 3}, {0x50, 0x41, 3}, {0x50, 0xF1, 3}, {0x51, 0x10, 3}}) {
            Fake f;
            CHECK(throws([&] { psu::request(f, bad, 10); }));
            CHECK(f.sent.empty());
        }
        Fake f;
        f.replies = {padded("51c1"), padded("51e0" + kIdle)};
        const auto d = psu::request(f, psu::kTelemetry, 100);
        CHECK(Bytes(d.begin(), d.begin() + 44) == unhex(kIdle));
        CHECK(f.drained && f.sent == padded("51e0"));
        Fake silent;
        CHECK(throws([&] { psu::request(silent, psu::kTelemetry, 20); }));
    }
    watch();
    std::printf("%s\n", failures ? "FAILED" : "ok");
    return failures ? 1 : 0;
}
