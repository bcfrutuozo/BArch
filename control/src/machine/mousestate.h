// The Scimitar's battery as the program holding the mouse last read it: ~/.local/state/barch/mouse.json, written by
// barch-lightsd (every ten seconds it asks the mouse anyway) and, on Linux while it is off, by agent/mouse.py (the same keys),
// read by BArch Control, barch-inbox and the bar's mouse widget. {"link": "receiver"|"cable"|"asleep"|"none",
// "battery": percent or -1, "at": seconds since the epoch}. Covered by tests/test_mousestate.cpp.
#pragma once
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QString>

#include <algorithm>

namespace mousestate {

inline QString path() { return QDir::homePath() + QStringLiteral("/.local/state/barch/mouse.json"); }

inline constexpr int kLow = 20;               // the first warning
inline constexpr int kEmpty = 10;             // the second
inline constexpr int kRearm = kLow + 10;      // charged past this, the warnings are given again
inline constexpr qint64 kStale = 15 * 60;     // older: whoever wrote it stopped (the lights service is off)
inline constexpr qint64 kRewrite = 5 * 60;    // unchanged, written again this often so it stays fresh

struct State {
    QString link = QStringLiteral("none");   // receiver, cable (charging), asleep (the receiver alone), none
    int battery = -1;
    qint64 at = 0;
    bool operator==(const State &o) const { return link == o.link && battery == o.battery; }          // at aside
};

inline State parse(const QJsonObject &o) {
    State s;
    s.link = o.value("link").toString(QStringLiteral("none"));
    s.battery = o.value("battery").toInt(-1);
    s.at = static_cast<qint64>(o.value("at").toDouble(0));
    return s;
}

inline QJsonObject json(const State &s) { return {{"link", s.link}, {"battery", s.battery}, {"at", static_cast<double>(s.at)}}; }

inline State read() {
    QFile f(path());
    return f.open(QIODevice::ReadOnly) ? parse(QJsonDocument::fromJson(f.readAll()).object()) : State{};
}

inline bool write(const State &s) {
    QDir().mkpath(QFileInfo(path()).absolutePath());
    QSaveFile f(path());
    return f.open(QIODevice::WriteOnly) && f.write(QJsonDocument(json(s)).toJson(QJsonDocument::Compact)) >= 0 && f.commit();
}

// whether the writer should write now: something changed, or the last write is getting old
inline bool due(const State &last, const State &now) { return !(last == now) || now.at - last.at >= kRewrite; }

inline bool fresh(const State &s, qint64 now) { return s.at > 0 && now - s.at < kStale; }
// a level that means anything: read lately, from the mouse itself
inline bool known(const State &s, qint64 now) { return fresh(s, now) && (s.link == "receiver" || s.link == "cable") && s.battery >= 0; }
// after the cable goes in or out, or the mouse comes or goes on the receiver, it takes a moment to answer: until it
// does, only the reading waited for counts (an "asleep" or the way it left would blink the icon away)
enum class Wait { Nothing, Awake, Cable, Receiver };
inline bool expected(Wait w, const State &s) {
    if (w == Wait::Nothing) return true;
    return s.battery >= 0 && (w == Wait::Awake || s.link == (w == Wait::Cable ? "cable" : "receiver"));
}
// on its battery and at or under kLow (on the cable it is charging)
inline bool low(const State &s, qint64 now) { return known(s, now) && s.link == "receiver" && s.battery <= kLow; }

// the warnings of one discharge: kLow, then kEmpty, each once. warned is the last one given (0: none yet);
// *say gets the one due now (0: nothing to say). Returns what warned becomes.
inline int warn(int warned, const State &s, qint64 now, int *say) {
    *say = 0;
    if (!known(s, now)) return warned;                                     // nothing new: as it was
    if (s.link == "cable" || s.battery >= kRearm) return 0;                // charging, or charged: again next time
    const int level = s.battery <= kEmpty ? kEmpty : s.battery <= kLow ? kLow : 0;
    if (level == 0 || (warned != 0 && warned <= level)) return warned;
    *say = level;
    return level;
}

// "Scimitar battery at 18%: plug its cable in." for a warning
inline QString warning(const State &s) {
    return QStringLiteral("Scimitar battery at %1%: plug its cable in.").arg(std::max(0, s.battery));
}

// "73%", "charging", "asleep", "not plugged in"... what a line about the mouse says. On its cable the mouse always says
// 100 % (OpenLinkHub saw the same: 85 % before plugging in, 100 % right after), so no level is shown there
inline QString describe(const State &s, qint64 now) {
    if (!fresh(s, now)) return QStringLiteral("not read lately");
    if (s.link == "asleep") return QStringLiteral("asleep");
    if (s.link == "none") return QStringLiteral("not plugged in");
    if (s.link == "cable") return QStringLiteral("charging");
    return s.battery >= 0 ? QStringLiteral("%1%").arg(s.battery) : QStringLiteral("?");
}

}  // namespace mousestate
