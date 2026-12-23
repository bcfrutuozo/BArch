// The Claude plan's usage as the tray shows it: the answer of Anthropic's OAuth usage endpoint (the one Claude Code
// calls for /usage) made into what the panel reads, the same shape as quickshell/claude/usage.py gives the bar.
// Pure (no network, no files): covered by tests/test_claude.cpp.
#pragma once
#include <QDateTime>
#include <QJsonArray>
#include <QJsonObject>
#include <QMap>
#include <QVariantList>
#include <QVariantMap>
#include <algorithm>

namespace claude {

inline QString planLabel(const QString &sub, const QString &tier) {
    static const QMap<QString, QString> tiers{{"default_claude_max_5x", "Max 5x"}, {"default_claude_max_20x", "Max 20x"},
                                              {"default_claude_pro", "Pro"}, {"default_claude_team", "Team"},
                                              {"default_claude_enterprise", "Enterprise"}};
    if (tiers.contains(tier)) return tiers[tier];
    if (!sub.isEmpty()) return sub.left(1).toUpper() + sub.mid(1);
    return tier.isEmpty() ? "?" : tier;
}

inline QVariantMap limitView(const QJsonObject &x, const QDateTime &now) {
    const QString kind = x["kind"].toString();
    const QJsonObject scope = x["scope"].toObject();
    QString scoped = scope["model"].toObject()["display_name"].toString();
    if (scoped.isEmpty()) scoped = scope["surface"].toObject()["display_name"].toString();
    QString label = kind == "session" ? "Session" : kind == "weekly_all" ? "Week" : !scoped.isEmpty() ? scoped : kind;
    const QString resets = x["resets_at"].toString();
    const QDateTime at = QDateTime::fromString(resets, Qt::ISODateWithMs);
    QVariantMap v{{"kind", kind}, {"label", label}, {"scope", scoped}, {"severity", x["severity"].toString()},
                  {"resets_at", resets}, {"is_active", x["is_active"].toBool()}};
    v["percent"] = x["percent"].isDouble() ? QVariant(x["percent"].toDouble()) : QVariant();
    v["resets_in_s"] = at.isValid() ? QVariant(now.secsTo(at)) : QVariant();
    return v;
}

// what the panel shows, from the plan in the login and the endpoint's answer
inline QVariantMap view(const QJsonObject &oauth, const QJsonObject &d, const QDateTime &now) {
    QVariantMap out;
    out["plan"] = QVariantMap{{"type", oauth["subscriptionType"].toString()}, {"tier", oauth["rateLimitTier"].toString()},
                              {"label", planLabel(oauth["subscriptionType"].toString(), oauth["rateLimitTier"].toString())}};
    QVariantList limits;
    for (const auto &x : d["limits"].toArray())
        if (x.isObject()) limits << limitView(x.toObject(), now);
    if (limits.isEmpty()) {          // the older shape: five_hour and seven_day only
        for (const auto &[kind, key] : {std::pair{"session", "five_hour"}, std::pair{"weekly_all", "seven_day"}}) {
            const QJsonObject v = d[key].toObject();
            if (!v.isEmpty())
                limits << limitView(QJsonObject{{"kind", kind}, {"percent", v["utilization"]}, {"resets_at", v["resets_at"]}}, now);
        }
    }
    for (const auto &s : d["weekly_scoped_shares"].toArray()) {
        const QJsonObject o = s.toObject();
        const int i = o["limit_index"].toInt(-1);
        if (i < 0 || i >= limits.size()) continue;
        QVariantMap l = limits[i].toMap();
        l["used_percent_of_weekly"] = o["used_percent_of_weekly"].toVariant();
        l["allowance_percent_of_weekly"] = o["allowance_percent_of_weekly"].toVariant();
        limits[i] = l;
    }
    QVariantList scoped;
    double worst = 0;
    for (const auto &l : limits) {
        const QVariantMap m = l.toMap();
        const QString kind = m["kind"].toString();
        if (kind == "session") out["session"] = m;
        else if (kind == "weekly_all") out["week"] = m;
        else scoped << m;
        worst = std::max(worst, m["percent"].toDouble());
    }
    out["limits"] = limits;
    out["scoped"] = scoped;
    out["worst"] = worst;
    QVariantList breakdown;
    for (const auto &r : d["seven_day_breakdown"].toObject()["rows"].toArray()) {
        const QJsonObject o = r.toObject();
        if (o["percent"].toDouble() <= 0) continue;
        const QString name = o["display_name"].toString();
        breakdown << QVariantMap{{"name", name.isEmpty() ? o["key"].toString() : name}, {"percent", o["percent"].toDouble()}};
    }
    out["breakdown"] = breakdown;
    const QJsonObject eu = d["extra_usage"].toObject();
    if (!eu.isEmpty())
        out["extra_usage"] = QVariantMap{{"enabled", eu["is_enabled"].toBool()}, {"used", eu["used_credits"].toVariant()},
                                         {"limit", eu["monthly_limit"].toVariant()}, {"currency", eu["currency"].toString()},
                                         {"utilization", eu["utilization"].toVariant()}};
    out["ok"] = true;
    return out;
}

// what the icon's color stands for: how much of the five-hour window is left, nothing once any limit passes 90 %
inline double left(const QVariantMap &u) {
    return u["worst"].toDouble() >= 90 ? 0 : 100 - u["session"].toMap()["percent"].toDouble();
}

}  // namespace claude
