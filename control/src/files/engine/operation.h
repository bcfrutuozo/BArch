// A copy or a move, whole: what it will do is worked out first (plan), the names already taken are asked, and only then it runs.
// Rules it never breaks: a file only shows under its name once it is complete; nothing is replaced that was not asked for; the
// source of a move goes away only after its copy is on the other disk and only if it did not change; folders are removed only
// when empty. One Operation is run once, in a thread of its caller; the rest may be called from others.
#pragma once
#include "disk.h"

#include <set>

namespace engine {

enum class Choice : uint8_t { Ask, Skip, Replace, Newer, Both };          // Ask left unanswered: skipped
enum class Phase : uint8_t { Ready, Looking, Working, Flushing, Removing, Done };

struct Pair { fs::path from, to; };
struct Conflict {
    size_t item;
    fs::path from, to;
    Info source, there;
    bool replaceable;          // a file for a file; else only Skip and Both
    Choice choice = Choice::Ask;
};
struct Fail { fs::path path; std::string why; };
struct Made { fs::path from, to; bool dir; uint64_t size; int64_t mtime; };
struct Progress {
    Phase phase = Phase::Ready;
    uint64_t bytes = 0, totalBytes = 0;
    size_t files = 0, totalFiles = 0;
    int lanes = 0;
    double speed = 0, left = -1;          // bytes and seconds; -1: not known yet
    fs::path current;
};

class Operation {
public:
    Operation(bool move, std::vector<Pair> pairs);
    ~Operation();

    bool resume = false;               // goes on with one that was cut (forget() it first): what is there and equal is not copied again
    bool makeParents = false;          // of an undo: folders that went away are made again
    int fixedLanes = 0;                // of tests: how many at a time, instead of measuring
    fs::path journal;                  // a folder: while it runs, a note there says what it was doing

    bool plan();                       // false: `refused` says why
    std::string refused;
    std::vector<Conflict> conflicts;          // to be answered between plan() and run()
    size_t losesCompression = 0;       // files compressed by NTFS whose copy will not be

    void run();
    Control control;
    Progress progress() const;

    // after run()
    std::vector<Fail> fails;
    std::string stopped;               // why it ended before the end: a full disk, a share gone; empty if it went through
    std::vector<Made> made;            // of a copy: everything new, folders first
    std::vector<Pair> moved;           // of a move: what to take back, and where from
    size_t skipped = 0, replaced = 0, done = 0;

    bool isMove() const { return m_move; }
    const std::string &id() const { return m_id; }
    std::vector<Pair> tops() const;          // where each thing asked for ended up

private:
    enum class Act : uint8_t { Make, Merge, Copy, Link, Rename };
    enum class State : uint8_t { Todo, Done, Already, Skipped, Failed };
    struct Item {
        size_t parent;
        fs::path from;          // of a child, only its name
        fs::path to;            // of a top or a folder, whole; else empty, or the name chosen
        Info info;
        Act act;
        State state = State::Todo;
        Choice choice = Choice::Ask;
        bool taken = false;          // there was something at its place
    };
    static constexpr size_t Top = size_t(-1);

    fs::path fromOf(size_t i) const;
    fs::path toOf(size_t i) const;
    void scan(size_t parent, const fs::path &from, const fs::path &to, const Info &info, const Info &there, bool rename);
    void children(size_t at, const fs::path &from, const fs::path &to, bool exists, bool rename);
    void fail(size_t i, const Error &e);
    void fail(const fs::path &p, const std::string &why);
    bool decide();
    void one(size_t i);
    void folders();
    void copies();
    void finish();
    void remove();
    void note(const std::string &path);
    fs::path part(const fs::path &dir);

    const bool m_move;
    const std::string m_id;
    std::vector<Pair> m_pairs;
    std::vector<Item> m_items;
    std::vector<size_t> m_queue;
    std::set<std::string> m_places;
    Lanes m_lanes;
    disk::Held m_note;
    bool m_flushEach = false, m_ntfs = false;

    mutable std::mutex m_lock;
    Progress m_progress;
    std::atomic<uint64_t> m_bytes{0}, m_waiting{0};
    std::atomic<size_t> m_files{0}, m_parts{0};
    std::atomic<bool> m_halt{false};
};

// "a.txt" -> "a (2).txt", and "a (copy).txt" for a copy beside its source
fs::path freeName(const fs::path &dir, const fs::path &name, bool folder, bool copy);
// takes back a copy: removes what it made, unless it was changed since or its source is gone
std::vector<Fail> undoCopy(const std::vector<Made> &made, Control &c, size_t &removed);
// the notes of operations that did not get to their end, whose process is gone
struct Cut { fs::path note; bool move; std::vector<Pair> pairs; };
std::vector<Cut> cutShort(const fs::path &journal);
void forget(const Cut &cut);          // removes the note and the pieces it left behind

}  // namespace engine
