// ~/.config/barch/keys.json, what the mouse's and the keyboard's bindable keys do (corsair::kButtons):
//   { "keys": { "thumb1": { "do": "keys", "keys": "ctrl+shift+t" }, ... },
//     "apps": [ { "exe": "game.exe", "keys": { ... } } ] }
// "apps" are what changes while that program is in front; a key it does not name stays as in "keys".
//   do: keys (keys) | macro (steps, repeat) | text (text) | open (target, args) | none
// BArch Control writes it; barch-lightsd follows it.
#pragma once
#include "binds.h"
#include "corsair.h"
#include "lightsettings.h"

#include <QJsonArray>

#include <map>
#include <memory>
#include <vector>

namespace bindsettings {

using ActionPtr = std::shared_ptr<const binds::Action>;
using Keys = std::map<int, ActionPtr>;          // by index of corsair::kButtons

struct App {
    QString exe;          // lower case
    Keys keys;
};

struct Config {
    Keys keys;
    std::vector<App> apps;
};

inline QString path() { return QDir::homePath() + QStringLiteral("/.config/barch/keys.json"); }

// nullptr: not understood, `error` says why
inline ActionPtr action(const QJsonObject &o, std::string *error = nullptr) {
    using Kind = binds::Action::Kind;
    auto a = std::make_shared<binds::Action>();
    const QString what = o["do"].toString();
    const auto fail = [error](const char *why) -> ActionPtr {
        if (error) *error = why;
        return nullptr;
    };
    if (what == "none") return a;
    if (what == "keys") {
        const auto keys = binds::parseKeys(o["keys"].toString().toStdString(), error);
        if (!keys) return nullptr;
        a->kind = Kind::Keys;
        a->keys = *keys;
    } else if (what == "macro") {
        const auto steps = binds::parseMacro(o["steps"].toString().toStdString(), error);
        if (!steps) return nullptr;
        a->kind = Kind::Macro;
        a->steps = *steps;
        a->repeat = o["repeat"].toBool();
    } else if (what == "text") {
        a->kind = Kind::Text;
        a->text = o["text"].toString().toStdString();
        if (a->text.empty()) return fail("empty");
    } else if (what == "open") {
        a->kind = Kind::Open;
        a->text = o["target"].toString().trimmed().toStdString();
        a->args = o["args"].toString().toStdString();
        if (a->text.empty()) return fail("empty");
    } else {
        return fail("unknown action");
    }
    return a;
}

inline Keys keys(const QJsonObject &o) {
    Keys out;
    for (auto it = o.begin(); it != o.end(); ++it) {
        const int b = corsair::button(it.key().toStdString());
        if (b < 0) continue;
        if (const auto a = action(it.value().toObject())) out[b] = a;
    }
    return out;
}

inline Config parse(const QJsonObject &o) {
    Config c{keys(o["keys"].toObject()), {}};
    const QJsonArray apps = o["apps"].toArray();
    for (const auto &v : apps) c.apps.push_back({v.toObject()["exe"].toString().toLower(), keys(v.toObject()["keys"].toObject())});
    return c;
}

inline bool bound(const Config &c, int button) {
    for (const App &a : c.apps)
        if (a.keys.contains(button)) return true;
    return c.keys.contains(button);
}

// "discord.exe" and "discord" are one program: the same keys.json serves both systems
inline bool sameProgram(const QString &a, const QString &b) {
    const auto bare = [](const QString &s) { return s.endsWith(QLatin1String(".exe")) ? s.chopped(4) : s; };
    return bare(a) == bare(b);
}

// what a key does with `exe` (lower case) in front; nullptr: nothing
inline ActionPtr lookup(const Config &c, int button, const QString &exe) {
    for (const App &a : c.apps)
        if (sameProgram(a.exe, exe))
            if (const auto it = a.keys.find(button); it != a.keys.end()) return it->second;
    const auto it = c.keys.find(button);
    return it != c.keys.end() ? it->second : nullptr;
}

inline bool write(const QJsonObject &o) {
    QDir().mkpath(QFileInfo(path()).absolutePath());
    QSaveFile f(path());
    return f.open(QIODevice::WriteOnly) && f.write(QJsonDocument(o).toJson()) >= 0 && f.commit();
}

}  // namespace bindsettings
