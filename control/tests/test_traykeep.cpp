#include "traykeep.h"

#include <cstdio>

static int failed = 0;
#define CHECK(x) do { if (!(x)) { std::printf("line %d: %s\n", __LINE__, #x); ++failed; } } while (0)

using traykeep::Entry;

static const wchar_t *kPF = L"{6D809377-6AF0-444B-8957-A3773F02200E}";

int main() {
    using traykeep::identity;
    // versions go, the rest stays
    CHECK(identity(std::wstring(kPF) + L"\\WindowsApps\\5319275A.WhatsAppDesktop_2.2646.103.0_x64__cv1g1gvanyjgm\\WhatsApp.Root.exe") ==
          identity(std::wstring(kPF) + L"\\WindowsApps\\5319275A.WhatsAppDesktop_2.2647.101.0_x64__cv1g1gvanyjgm\\WhatsApp.Root.exe"));
    CHECK(identity(L"C:\\Users\\u\\AppData\\Local\\Discord\\app-1.0.9271\\Discord.exe") == L"c:\\users\\u\\appdata\\local\\discord\\app-#\\discord.exe");
    CHECK(identity(L"{1AC14E77-02E7-4E5D-B744-2EB1AE5198B7}\\DriverStore\\FileRepository\\nv_dispi.inf_amd64_a627cd0923d8a1e4\\x.exe") ==
          identity(L"{1AC14E77-02E7-4E5D-B744-2EB1AE5198B7}\\DriverStore\\FileRepository\\nv_dispi.inf_amd64_da51e5796702c926\\x.exe"));
    CHECK(identity(L"X\\nv_dispi.inf_amd64_a627cd0923d8a1e4\\x.exe") != identity(L"X\\nv_dispig.inf_amd64_cc526ccc3287f5cd\\x.exe"));
    CHECK(identity(L"X\\Office16\\OUTLOOK.EXE") == L"x\\office16\\outlook.exe");          // no dot: not a version
    CHECK(identity(L"X\\Office16\\OUTLOOK.EXE") != identity(L"X\\Office15\\OUTLOOK.EXE"));
    CHECK(identity(L"X\\Programs\\App\\v12.3\\app.exe") == L"x\\programs\\app\\v#\\app.exe");
    CHECK(identity(std::wstring(kPF)) == L"{6d809377-6af0-444b-8957-a3773f02200e}");

    // UIOrderList: little-endian uint64s
    const std::vector<uint64_t> ids{0x0102030405060708ull, 42};
    const auto bytes = traykeep::encode(ids);
    CHECK(bytes.size() == 16 && bytes[0] == 0x08 && bytes[7] == 0x01 && bytes[8] == 42);
    CHECK(traykeep::decode(bytes) == ids);

    const std::wstring wa1 = std::wstring(kPF) + L"\\WindowsApps\\W_1.0.0.0_x64__p\\W.exe";
    const std::wstring wa2 = std::wstring(kPF) + L"\\WindowsApps\\W_1.0.1.0_x64__p\\W.exe";

    {   // a new app: shown, nothing else
        const std::vector<Entry> e{{1, L"a.exe", true, true}, {2, L"b.exe", false, true}};
        const auto p = traykeep::plan(e, {1}, {1, 2});
        CHECK(p.promote.size() == 1 && p.promote[0] == std::make_pair(uint64_t(2), true));
        CHECK(!p.orderChanged && p.remove.empty());
    }
    {   // nothing new: nothing to do, even for an icon hidden on purpose
        const std::vector<Entry> e{{1, L"a.exe", true, true}, {2, L"b.exe", false, true}};
        const auto p = traykeep::plan(e, {1, 2}, {1, 2});
        CHECK(p.promote.empty() && !p.orderChanged && p.remove.empty());
    }
    {   // an update: the new id in the old one's place, its state, the old key gone
        const std::vector<Entry> e{{1, L"a.exe", true, true}, {5, wa1, true, false}, {3, L"c.exe", true, true}, {9, wa2, false, true}};
        const auto p = traykeep::plan(e, {1, 5, 3}, {1, 5, 3, 9});
        CHECK(p.promote.size() == 1 && p.promote[0] == std::make_pair(uint64_t(9), true));
        CHECK(p.orderChanged && (p.order == std::vector<uint64_t>{1, 9, 3}));
        CHECK((p.remove == std::vector<uint64_t>{5}));
        CHECK(p.moved.size() == 1 && p.moved[0] == std::make_pair(uint64_t(9), uint64_t(5)));
    }
    {   // an update of an app hidden on purpose stays hidden; not yet in the list: it goes in
        const std::vector<Entry> e{{5, wa1, false, false}, {3, L"c.exe", true, true}, {9, wa2, true, true}};
        const auto p = traykeep::plan(e, {5, 3}, {3, 5});
        CHECK(p.promote.size() == 1 && p.promote[0] == std::make_pair(uint64_t(9), false));
        CHECK((p.order == std::vector<uint64_t>{3, 9}));
    }
    {   // the old version still on disk: kept, the new one right after it
        const std::vector<Entry> e{{5, wa1, true, true}, {9, wa2, true, true}, {3, L"c.exe", true, true}};
        const auto p = traykeep::plan(e, {5, 3}, {5, 3, 9});
        CHECK(p.remove.empty() && (p.order == std::vector<uint64_t>{5, 9, 3}));
    }
    {   // two old versions: the leftmost gives its place, both gone
        const std::wstring wa0 = std::wstring(kPF) + L"\\WindowsApps\\W_0.9.0.0_x64__p\\W.exe";
        const std::vector<Entry> e{{4, wa0, true, false}, {5, wa1, true, false}, {9, wa2, true, true}, {3, L"c.exe", true, true}};
        const auto p = traykeep::plan(e, {4, 5, 3}, {3, 5, 4, 9});
        CHECK((p.order == std::vector<uint64_t>{3, 9}));
        CHECK(p.remove.size() == 2);
    }
    {   // the same executable with several icons (Explorer's) is never one replacing another
        const std::vector<Entry> e{{1, L"X\\explorer.exe", true, true}, {2, L"x\\Explorer.exe", false, true}};
        const auto p = traykeep::plan(e, {1}, {1, 2});
        CHECK(!p.orderChanged && p.remove.empty() && p.promote.size() == 1);
    }

    using traykeep::App;
    const std::wstring idW = identity(wa1);
    {   // memory: the apps left to right, each one once, its shown state; the absent ones stay where they stood
        const std::vector<Entry> e{{1, L"a.exe", true, true}, {9, wa2, false, true}, {3, L"c.exe", true, true}, {4, L"d.exe", true, true}};
        const std::vector<App> old{{L"z.exe", true}, {L"a.exe", true}, {L"gone.exe", false}, {L"c.exe", true}};
        const auto m = traykeep::remember(e, {3, 1, 9}, old);
        CHECK((m == std::vector<App>{{L"z.exe", true}, {L"c.exe", true}, {L"a.exe", true}, {L"gone.exe", false}, {idW, false}, {L"d.exe", true}}));
        CHECK(traykeep::remember(e, {3, 1, 9}, m) == m);
    }
    {   // the old key already gone: the new version goes back after the app it followed, in its shown state
        const std::vector<Entry> e{{9, wa2, false, true}, {1, L"a.exe", true, true}, {3, L"c.exe", true, true}};
        const auto p = traykeep::plan(e, {1, 3}, {9, 1, 3}, {{L"a.exe", true}, {idW, true}, {L"c.exe", true}});
        CHECK(p.promote.size() == 1 && p.promote[0] == std::make_pair(uint64_t(9), true));
        CHECK(p.orderChanged && (p.order == std::vector<uint64_t>{1, 9, 3}));
        CHECK((p.restored == std::vector<uint64_t>{9}) && p.remove.empty() && p.moved.empty());
    }
    {   // ... hidden on purpose: stays hidden; first in memory: first in the list
        const std::vector<Entry> e{{1, L"a.exe", true, true}, {9, wa2, true, true}};
        const auto p = traykeep::plan(e, {1}, {1, 9}, {{idW, false}, {L"a.exe", true}});
        CHECK(p.promote.size() == 1 && p.promote[0] == std::make_pair(uint64_t(9), false));
        CHECK((p.order == std::vector<uint64_t>{9, 1}));
    }
    {   // its left neighbours gone too: before the next one remembered to its right
        const std::vector<Entry> e{{9, wa2, true, true}, {1, L"a.exe", true, true}, {3, L"c.exe", true, true}};
        const auto p = traykeep::plan(e, {1, 3}, {9, 1, 3}, {{L"a.exe", true}, {L"x.exe", true}, {idW, true}, {L"c.exe", true}});
        CHECK((p.order == std::vector<uint64_t>{1, 9, 3}));
        const auto q = traykeep::plan(e, {1, 3}, {1, 9, 3}, {{L"x.exe", true}, {idW, true}, {L"c.exe", true}, {L"a.exe", true}});
        CHECK((q.order == std::vector<uint64_t>{1, 9, 3}) && !q.orderChanged);
    }
    {   // an app never seen, or another icon of an app that has one: shown, where Explorer put it
        const std::vector<Entry> e{{1, L"X\\explorer.exe", true, true}, {2, L"X\\explorer.exe", false, true}, {5, L"new.exe", false, true}};
        const auto p = traykeep::plan(e, {1}, {5, 2, 1}, {{L"x\\explorer.exe", true}});
        CHECK(p.promote.size() == 2 && !p.orderChanged && p.restored.empty());
    }
    return failed ? 1 : 0;
}
