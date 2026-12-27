// The copy engine from a terminal, for tests/engine.sh: to kill it half way, fill disks, and compare what came out.
//   engine_cli copy|move [--choice skip|replace|newer|both] [--lanes N] [--journal DIR] [--cancel MS] [--pause MS] [--undo] [--quiet] FROM... TO_FOLDER
//   engine_cli continue|forget JOURNAL
#include "operation.h"

#include <chrono>
#include <cstdio>
#include <cstring>
#include <thread>

using namespace engine;
using namespace std::chrono;

static Choice choice(const std::string &s) { return s == "replace" ? Choice::Replace : s == "newer" ? Choice::Newer : s == "both" ? Choice::Both : Choice::Skip; }

static int report(Operation &op, bool quiet, double seconds) {
    const Progress p = op.progress();
    for (const Fail &f : op.fails) if (!quiet) printf("fail: %s: %s\n", f.path.string().c_str(), f.why.c_str());
    printf("done=%zu skipped=%zu replaced=%zu fails=%zu bytes=%llu/%llu files=%zu/%zu lanes=%d %.2fs %.0f MB/s%s%s\n", op.done, op.skipped, op.replaced, op.fails.size(),
           (unsigned long long)p.bytes, (unsigned long long)p.totalBytes, p.files, p.totalFiles, p.lanes, seconds, double(p.bytes) / 1e6 / std::max(seconds, 0.001),
           op.stopped.empty() ? "" : " stopped: ", op.stopped.c_str());
    return op.control.cancelled() ? 3 : op.fails.empty() && op.stopped.empty() ? 0 : 1;
}

int main(int argc, char **argv) {
    std::vector<fs::path> paths;
    std::string what = argc > 1 ? argv[1] : "", pick = "skip", journal;
    int lanes = 0, cancel = 0, pause = 0;
    bool undo = false, quiet = false;
    for (int i = 2; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--choice") pick = argv[++i];
        else if (a == "--lanes") lanes = atoi(argv[++i]);
        else if (a == "--journal") journal = argv[++i];
        else if (a == "--cancel") cancel = atoi(argv[++i]);
        else if (a == "--pause") pause = atoi(argv[++i]);
        else if (a == "--undo") undo = true;
        else if (a == "--quiet") quiet = true;
        else paths.emplace_back(a);
    }
    const auto go = [&](Operation &op) {
        op.fixedLanes = lanes;
        op.journal = journal;
        const auto start = steady_clock::now();
        if (!op.plan()) { printf("refused: %s\n", op.refused.c_str()); return 2; }
        const double planned = duration<double>(steady_clock::now() - start).count();
        for (Conflict &c : op.conflicts) c.choice = choice(pick);
        if (!quiet) printf("plan %.2fs, %zu conflicts%s\n", planned, op.conflicts.size(), op.losesCompression ? ", compressed files" : "");
        std::thread aside([&] {
            if (cancel) { std::this_thread::sleep_for(milliseconds(cancel)); op.control.cancel(); }
            if (pause) { std::this_thread::sleep_for(milliseconds(pause)); op.control.pause(true); std::this_thread::sleep_for(milliseconds(500)); op.control.pause(false); }
        });
        op.run();
        const int code = report(op, quiet, duration<double>(steady_clock::now() - start).count());
        aside.join();
        return code;
    };
    if (what == "continue" || what == "forget") {
        int code = 0;
        for (const Cut &cut : cutShort(paths.at(0))) {
            printf("cut: %s of %zu\n", cut.move ? "move" : "copy", cut.pairs.size());
            forget(cut);
            if (what == "forget") continue;
            Operation op(cut.move, cut.pairs);
            op.resume = true;
            code = go(op);
        }
        return code;
    }
    if ((what != "copy" && what != "move") || paths.size() < 2) return 64;
    const fs::path to = fs::absolute(paths.back());
    std::vector<Pair> pairs;
    for (size_t i = 0; i + 1 < paths.size(); ++i) { const fs::path f = fs::absolute(paths[i]); pairs.push_back({f, to / f.filename()}); }
    Operation op(what == "move", pairs);
    const int code = go(op);
    if (!undo || code == 2) return code;
    if (what == "copy") {
        Control c;
        size_t n = 0;
        const auto fails = undoCopy(op.made, c, n);
        printf("undone: %zu removed, %zu kept\n", n, fails.size());
    } else {
        std::vector<Pair> back;
        for (const Pair &p : op.moved) back.push_back({p.to, p.from});
        Operation u(true, back);
        u.makeParents = true;
        if (go(u) == 2) return 2;
    }
    return code;
}
