// What a bound key does: a shortcut, a macro, a text, something to open. They are read from text here, and Player plays
// them. No Qt and no system: what comes out goes to a Sink, and the time is handed in, so the tests drive it.
#pragma once
#include "keynames.h"

#include <chrono>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace binds {

using Time = std::chrono::steady_clock::time_point;
using Ms = std::chrono::milliseconds;

inline constexpr int kTapMs = 25;             // how long a macro holds a key, and waits after it: a game's frame
inline constexpr int kRepeatDelayMs = 400;    // a held shortcut repeats as a held key does
inline constexpr int kRepeatMs = 33;
inline constexpr int kMaxWaitMs = 60000;

struct Step {
    enum class Do : uint8_t { Down, Up, Wait } what;
    int value;      // key, or milliseconds
    bool operator==(const Step &) const = default;
};

struct Action {
    enum class Kind : uint8_t { None, Keys, Macro, Text, Open } kind = Kind::None;
    std::vector<int> keys;            // Keys: held together, modifiers first
    std::vector<Step> steps;          // Macro
    bool repeat = false;              // Macro: again and again while the button is held
    std::string text;                 // Text: what to type. Open: a program, a file, a folder or a URL
    std::string args;                 // Open
};

// "ctrl+shift+t". Nothing: not understood, `error` says why
std::optional<std::vector<int>> parseKeys(std::string_view s, std::string *error = nullptr);
// "ctrl+c 150ms ctrl+v", with "+a" and "-a" to press and to let go: separated by spaces
std::optional<std::vector<Step>> parseMacro(std::string_view s, std::string *error = nullptr);

class Sink {
public:
    virtual ~Sink() = default;
    virtual void key(int key, bool down) = 0;
    virtual void text(const std::string &utf8) = 0;
    virtual void open(const std::string &target, const std::string &args) = 0;
};

// a button keeps the action it was pressed with until it is let go, whatever changes meanwhile
class Player {
public:
    explicit Player(Sink &sink) : m_sink(sink) {}
    void press(int button, const std::shared_ptr<const Action> &action, Time now);
    void release(int button, Time now);
    std::optional<Time> due() const;      // when tick() has something to do; nothing: not before another press
    void tick(Time now);
    void clear();                         // everything let go

private:
    struct Active {
        std::shared_ptr<const Action> action;
        std::vector<int> down{};          // what it holds
        size_t step = 0;                  // a macro's
        Time next{};
        bool held = true;                 // the button is
        bool ended = false;
    };
    void down(Active &a, int key);
    void up(Active &a, int key);
    void letGo(Active &a);
    void run(Active &a, Time now);        // a macro, up to now

    Sink &m_sink;
    std::map<int, Active> m_active;
    std::map<int, int> m_count;           // two buttons may hold the same key
    int m_repeating = -1;                 // the button whose key repeats: the last one pressed
    Time m_repeat{};
};

}  // namespace binds
