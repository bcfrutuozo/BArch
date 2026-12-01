#include "binds.h"

#include <algorithm>
#include <charconv>

namespace binds {
namespace {

void say(std::string *error, std::string what) {
    if (error) *error = std::move(what);
}

std::optional<int> keyNamed(std::string_view name, std::string *error) {
    const int k = keynames::find(name);
    if (k >= 0) return k;
    say(error, name.empty() ? "a key is missing" : "no key called \"" + std::string(name) + "\"");
    return std::nullopt;
}

bool repeats(int key) {
    return !keynames::modifier(key) && keynames::all()[static_cast<size_t>(key)].kind != keynames::Kind::Button;
}

}  // namespace

std::optional<std::vector<int>> parseKeys(std::string_view s, std::string *error) {
    std::vector<int> keys;
    while (true) {
        const size_t plus = s.find('+');
        const auto k = keyNamed(s.substr(0, plus), error);
        if (!k) return std::nullopt;
        if (std::find(keys.begin(), keys.end(), *k) == keys.end()) keys.push_back(*k);
        if (plus == s.npos) break;
        s.remove_prefix(plus + 1);
    }
    std::stable_partition(keys.begin(), keys.end(), keynames::modifier);
    return keys;
}

std::optional<std::vector<Step>> parseMacro(std::string_view s, std::string *error) {
    using enum Step::Do;
    constexpr std::string_view blank = " \t\r\n";
    std::vector<Step> steps;
    for (size_t at = s.find_first_not_of(blank); at != s.npos; at = s.find_first_not_of(blank, at)) {
        const size_t end = std::min(s.find_first_of(blank, at), s.size());
        const std::string_view word = s.substr(at, end - at);
        at = end;
        if (word.size() > 2 && word.find_first_not_of("0123456789") == word.size() - 2 && word.ends_with("ms")) {
            int ms = 0;
            const auto [p, e] = std::from_chars(word.data(), word.data() + word.size() - 2, ms);
            if (e != std::errc() || ms > kMaxWaitMs) {
                say(error, "a wait is at most " + std::to_string(kMaxWaitMs) + "ms");
                return std::nullopt;
            }
            steps.push_back({Wait, ms});
        } else if (word.size() > 1 && (word[0] == '+' || word[0] == '-')) {
            const auto k = keyNamed(word.substr(1), error);
            if (!k) return std::nullopt;
            steps.push_back({word[0] == '+' ? Down : Up, *k});
        } else {
            const auto keys = parseKeys(word, error);
            if (!keys) return std::nullopt;
            for (const int k : *keys) steps.push_back({Down, k});
            steps.push_back({Wait, kTapMs});
            for (auto k = keys->rbegin(); k != keys->rend(); ++k) steps.push_back({Up, *k});
            steps.push_back({Wait, kTapMs});
        }
    }
    if (steps.empty()) {
        say(error, "empty");
        return std::nullopt;
    }
    return steps;
}

void Player::down(Active &a, int key) {
    if (std::find(a.down.begin(), a.down.end(), key) != a.down.end()) return;
    a.down.push_back(key);
    if (m_count[key]++ == 0) m_sink.key(key, true);
}

void Player::up(Active &a, int key) {
    const auto it = std::find(a.down.begin(), a.down.end(), key);
    if (it == a.down.end()) return;
    a.down.erase(it);
    if (--m_count[key] == 0) m_sink.key(key, false);
}

void Player::letGo(Active &a) {
    while (!a.down.empty()) up(a, a.down.back());
}

void Player::run(Active &a, Time now) {
    while (!a.ended && a.next <= now) {
        if (a.step == a.action->steps.size()) {
            letGo(a);          // what it left pressed
            a.step = 0;
            a.ended = !a.held || !a.action->repeat;
            a.next = now + Ms(kTapMs);          // never a loop with no time in it
            continue;
        }
        const Step s = a.action->steps[a.step++];
        if (s.what == Step::Do::Down) down(a, s.value);
        else if (s.what == Step::Do::Up) up(a, s.value);
        else a.next += Ms(s.value);
    }
}

void Player::press(int button, const std::shared_ptr<const Action> &action, Time now) {
    if (const auto it = m_active.find(button); it != m_active.end()) {          // its macro still plays
        it->second.held = true;
        return;
    }
    if (!action) return;
    switch (action->kind) {
    case Action::Kind::None: return;
    case Action::Kind::Text: m_sink.text(action->text); return;
    case Action::Kind::Open: m_sink.open(action->text, action->args); return;
    case Action::Kind::Keys:
    case Action::Kind::Macro: break;
    }
    Active &a = m_active[button] = {.action = action, .next = now};
    m_repeating = -1;
    if (action->kind == Action::Kind::Macro) {
        run(a, now);
        return;
    }
    for (const int k : action->keys) down(a, k);
    if (action->keys.empty() || !repeats(action->keys.back())) return;
    m_repeating = button;
    m_repeat = now + Ms(kRepeatDelayMs);
}

void Player::release(int button, Time now) {
    const auto it = m_active.find(button);
    if (it == m_active.end()) return;
    Active &a = it->second;
    a.held = false;
    if (a.action->kind == Action::Kind::Macro) {          // it plays to its end
        run(a, now);
        if (!a.ended) return;
    } else {
        letGo(a);
    }
    if (m_repeating == button) m_repeating = -1;
    m_active.erase(it);
}

std::optional<Time> Player::due() const {
    std::optional<Time> t;
    if (m_repeating >= 0) t = m_repeat;
    for (const auto &[button, a] : m_active)
        if (a.action->kind == Action::Kind::Macro && !a.ended) t = t ? std::min(*t, a.next) : a.next;
    return t;
}

void Player::tick(Time now) {
    if (m_repeating >= 0 && m_repeat <= now) {
        m_sink.key(m_active.at(m_repeating).action->keys.back(), true);
        m_repeat = now + Ms(kRepeatMs);
    }
    for (auto it = m_active.begin(); it != m_active.end();) {
        Active &a = it->second;
        if (a.action->kind == Action::Kind::Macro) run(a, now);
        // one that ended stays while its button is down, so holding it does not start it again
        if (a.ended && !a.held) it = m_active.erase(it);
        else ++it;
    }
}

void Player::clear() {
    for (auto &[button, a] : m_active) letGo(a);
    m_active.clear();
    m_repeating = -1;
}

}  // namespace binds
