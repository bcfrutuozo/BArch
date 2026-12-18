// What barch-inbox counts, without the network: the answers of the music and video pipelines turned into the sources
// the tray shows (the music and video lines of quickshell/inbox/inbox.sh), the tooltip, and the line a notification
// says when one of them grew. Covered by tests/test_inbox.cpp.
#pragma once
#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>

namespace inbox {

struct Source {
    QString id;          // music, library, video
    QString label;       // "Music review"
    QString what;        // "album(s) to review": what the count counts, for the notification
    QString page;        // BArch Control's page: music/review
    int count = 0;
    bool ok = false;     // answered this time (a source not configured never is)
};

inline QList<Source> sources() {
    return {{"music", "Music review", "album(s) to review", "music/review"},
            {"library", "Music library", "library album(s) to decide", "music/library"},
            {"video", "Video dub", "dub job(s) to review", "video/dub"}};
}

// /api/status of either pipeline: {"ok": true, "counts": {"review": n, ...}}
inline int reviewCount(const QJsonObject &status, bool *ok) {
    *ok = status.value("ok").toBool() && status.value("counts").isObject();
    return *ok ? status.value("counts").toObject().value("review").toInt() : 0;
}

// /api/library/sweep: {"ok": true, "decide": [...]}
inline int decideCount(const QJsonObject &sweep, bool *ok) {
    *ok = sweep.value("ok").toBool() && sweep.value("decide").isArray();
    return *ok ? int(sweep.value("decide").toArray().size()) : 0;
}

inline int total(const QList<Source> &s) {
    int n = 0;
    for (const Source &x : s) n += x.count;
    return n;
}

// the first source with something: what a click opens
inline QString firstPage(const QList<Source> &s) {
    for (const Source &x : s)
        if (x.count > 0) return x.page;
    return "music/review";
}

// "BArch Inbox\nMusic review 19\n..." (Windows cuts a tooltip at 127 characters)
inline QString tooltip(const QList<Source> &s, bool anyAnswer) {
    QString t = "BArch Inbox";
    if (!anyAnswer) return t + "\nthe NAS is not answering";
    for (const Source &x : s) {
        if (x.ok && x.count > 0) t += QString("\n%1 %2").arg(x.label).arg(x.count);
        else if (!x.ok) t += "\n" + x.label + ": no answer";
    }
    if (total(s) == 0) t += "\nnothing waits for you";
    return t.left(127);
}

// what grew since the last answer, one line each: "3 new album(s) to review (19 in all)"; nothing on the first answer
// (before = empty) nor for a source that did not answer either time
inline QStringList grown(const QList<Source> &before, const QList<Source> &now) {
    QStringList lines;
    for (const Source &n : now) {
        for (const Source &b : before) {
            if (b.id != n.id || !b.ok || !n.ok || n.count <= b.count) continue;
            lines << QString("%1 new %2 (%3 in all)").arg(n.count - b.count).arg(n.what).arg(n.count);
        }
    }
    return lines;
}

}  // namespace inbox
