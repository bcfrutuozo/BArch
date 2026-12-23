#include "levels.h"
#include "usage.h"

#include <QJsonDocument>
#include <cstdio>

static int failed = 0;
#define CHECK(x) do { if (!(x)) { std::printf("line %d: %s\n", __LINE__, #x); ++failed; } } while (0)

static QJsonObject json(const char *s) { return QJsonDocument::fromJson(s).object(); }

int main() {
    const QDateTime now = QDateTime::fromString("2026-12-03T10:00:00Z", Qt::ISODate);

    CHECK(claude::planLabel("max", "default_claude_max_5x") == "Max 5x");
    CHECK(claude::planLabel("pro", "default_claude_ai") == "Pro");
    CHECK(claude::planLabel("", "") == "?");

    {   // today's shape: limits, the scoped share, the breakdown, extra usage
        const auto d = json(R"({
            "limits": [
                {"kind": "session", "percent": 42.4, "resets_at": "2026-12-03T12:30:00Z"},
                {"kind": "weekly_all", "percent": 13, "resets_at": "2026-12-08T10:00:00+00:00"},
                {"kind": "weekly_model", "percent": 91, "scope": {"model": {"display_name": "Fable"}}}
            ],
            "weekly_scoped_shares": [{"limit_index": 2, "used_percent_of_weekly": 7, "allowance_percent_of_weekly": 20}],
            "seven_day_breakdown": {"rows": [{"display_name": "Claude Code", "percent": 80}, {"key": "chat", "percent": 20},
                                             {"display_name": "Nothing", "percent": 0}]},
            "extra_usage": {"is_enabled": true, "used_credits": 3.5, "monthly_limit": 50, "currency": "USD"}
        })");
        const auto v = claude::view(json(R"({"subscriptionType": "max", "rateLimitTier": "default_claude_max_5x"})"), d, now);
        CHECK(v["ok"].toBool());
        CHECK(v["plan"].toMap()["label"] == "Max 5x");
        const auto s = v["session"].toMap();
        CHECK(s["label"] == "Session" && qFuzzyCompare(s["percent"].toDouble(), 42.4));
        CHECK(s["resets_in_s"].toLongLong() == 2 * 3600 + 30 * 60);
        CHECK(v["week"].toMap()["resets_in_s"].toLongLong() == 5 * 24 * 3600);
        const auto scoped = v["scoped"].toList();
        CHECK(scoped.size() == 1 && scoped[0].toMap()["label"] == "Fable");
        CHECK(scoped[0].toMap()["allowance_percent_of_weekly"].toInt() == 20);
        CHECK(!scoped[0].toMap()["resets_in_s"].isValid());
        CHECK(v["worst"].toDouble() == 91 && claude::left(v) == 0);
        const auto b = v["breakdown"].toList();
        CHECK(b.size() == 2 && b[1].toMap()["name"] == "chat");
        CHECK(v["extra_usage"].toMap()["enabled"].toBool() && v["extra_usage"].toMap()["used"].toDouble() == 3.5);
    }
    {   // the older shape: five_hour and seven_day
        const auto d = json(R"({"five_hour": {"utilization": 75, "resets_at": "2026-12-03T11:00:00Z"},
                                "seven_day": {"utilization": 30, "resets_at": null}})");
        const auto v = claude::view(QJsonObject{}, d, now);
        CHECK(v["session"].toMap()["percent"].toDouble() == 75);
        CHECK(v["session"].toMap()["resets_in_s"].toLongLong() == 3600);
        CHECK(v["week"].toMap()["percent"].toDouble() == 30);
        CHECK(claude::left(v) == 25);
        CHECK(!v.contains("extra_usage"));
    }
    {   // nothing known: no session, no week
        const auto v = claude::view(QJsonObject{}, QJsonObject{}, now);
        CHECK(!v.contains("session") && v["limits"].toList().isEmpty() && v["worst"].toDouble() == 0);
    }
    {   // the bar's colors: the palette's three, and between them
        const levels::Tones t = levels::tones(json(R"({"colors": {"green": "#00ff00", "yellow": "#ffff00", "red": "#ff0000"}})"), true);
        CHECK(levels::color(100, t) == QColor("#00ff00") && levels::color(57.5, t) == QColor("#ffff00"));
        CHECK(levels::color(15, t) == QColor("#ff0000") && levels::color(0, t) == QColor("#ff0000"));
        CHECK(levels::color(78.75, t) == QColor("#80ff00"));
        CHECK(levels::tones(QJsonObject{}, true).green == QColor("#50fa7b") && levels::tones(QJsonObject{}, false).red == QColor("#d20f39"));
    }
    return failed ? 1 : 0;
}
