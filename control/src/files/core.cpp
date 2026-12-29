#include "core.h"

#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QMap>
#include <QRegularExpression>
#include <QSet>
#include <QStringDecoder>

#include <algorithm>
#include <functional>

namespace files {

QString sizeText(qint64 b) {
    if (b < 1000) return QString::number(b) + " B";
    static const char *units[] = {"KB", "MB", "GB", "TB", "PB"};
    double v = b;
    int u = -1;
    while (v >= 999.5 && u < 4) { v /= 1000; ++u; }
    return QString::number(v, 'f', v < 9.95 ? 1 : 0) + ' ' + units[u];
}

QString whenText(const QDateTime &when, const QDateTime &now) {
    if (!when.isValid()) return {};
    const QLocale en = QLocale::c();
    const qint64 days = when.date().daysTo(now.date());
    if (days == 0) return "Today " + when.toString("HH:mm");
    if (days == 1) return "Yesterday " + when.toString("HH:mm");
    if (when.date().year() == now.date().year()) return en.toString(when, "d MMM HH:mm");
    return en.toString(when, "d MMM yyyy");
}

QString fold(const QString &s) {
    QString out;
    out.reserve(s.size());
    for (const QChar c : s.normalized(QString::NormalizationForm_D))
        if (c.category() != QChar::Mark_NonSpacing) out += c.toLower();
    return out;
}

bool passes(const Filter &f, const QString &kind, const QString &name, qint64 bytes, const QDateTime &modified, const QDateTime &now) {
    const bool dir = kind == "folder";
    if (!f.type.isEmpty()) {
        static const QStringList papers{"doc", "docx", "odt", "rtf", "xls", "xlsx", "ods", "csv", "ppt", "pptx", "odp", "epub", "mobi"};
        const bool paper = kind == "pdf" || (!dir && papers.contains(name.section('.', -1).toLower()));
        if (f.type == "document" ? !paper : f.type != kind) return false;
    }
    if (!f.size.isEmpty()) {
        if (dir) return false;
        static const QHash<QString, qint64> least{{"1M", 1000000}, {"10M", 10000000}, {"100M", 100000000}, {"1G", 1000000000}};
        if (f.size == "small" ? bytes >= 1000000 : bytes < least.value(f.size)) return false;
    }
    if (!f.when.isEmpty()) {
        const QDate today = now.date(), from = f.when == "today" ? today : f.when == "week" ? today.addDays(-6) : f.when == "month" ? today.addMonths(-1) : today.addYears(-1);
        if (modified.date() < from) return false;
    }
    return true;
}

bool nameMatches(const QString &name, const QString &query) {
    const QString n = fold(name), q = fold(query.trimmed());
    if (q.isEmpty()) return false;
    if (q.contains('*') || q.contains('?'))
        return QRegularExpression(QRegularExpression::wildcardToRegularExpression(q, QRegularExpression::NonPathWildcardConversion)).match(n).hasMatch();
    const QStringList words = q.split(' ', Qt::SkipEmptyParts);
    return std::all_of(words.begin(), words.end(), [&](const QString &w) { return n.contains(w); });
}

static bool under(const QString &path, const QString &root) {
    return path == root || path.startsWith(root.endsWith('/') ? root : root + '/');
}

QList<Crumb> crumbs(const QString &path, const QList<Root> &roots) {
    const Root *best = nullptr;
    for (const Root &r : roots)
        if (!r.path.isEmpty() && under(path, r.path) && (!best || r.path.size() > best->path.size())) best = &r;
    QList<Crumb> out;
    QString at, rest = path;
    if (best) {
        out.append({best->label, best->path});
        at = best->path;
        rest = path.mid(at.size());
    } else if (path.startsWith("//")) {          // \\server\share
        at = "//" + path.mid(2).section('/', 0, 1);
        out.append({at.mid(2), at});
        rest = path.mid(at.size());
    }
    for (const QString &part : rest.split('/', Qt::SkipEmptyParts)) {
        if (!at.isEmpty() || path.startsWith('/')) { if (!at.endsWith('/')) at += '/'; }
        at += part;
        out.append({part, at.endsWith(':') ? at + '/' : at});
    }
    return out;
}

QString typedPath(QString t, const QString &here, const QString &home) {
    t = t.trimmed();
    if (t.size() > 1 && ((t.startsWith('"') && t.endsWith('"')) || (t.startsWith('\'') && t.endsWith('\'')))) t = t.mid(1, t.size() - 2);
    if (t.startsWith("file://")) {
        t = QString::fromUtf8(QByteArray::fromPercentEncoding(t.mid(7).toUtf8()));
        if (QRegularExpression("^/[A-Za-z]:").match(t).hasMatch()) t.remove(0, 1);
    }
#ifdef Q_OS_WIN
    t.replace('\\', '/');
    if (QRegularExpression("^[A-Za-z]:$").match(t).hasMatch()) t += '/';
#endif
    if (t.isEmpty()) return here;
    if (t == "~" || t.startsWith("~/")) t = home + t.mid(1);
    if (!t.startsWith('/') && !QRegularExpression("^[A-Za-z]:/").match(t).hasMatch()) t = here + '/' + t;
    return QDir::cleanPath(t);
}

static QString unescape(const QString &s) {          // \040 and friends
    static const QRegularExpression rx("\\\\([0-7]{3})");
    QByteArray out;
    const QByteArray in = s.toUtf8();
    for (int i = 0; i < in.size(); ++i) {
        if (in[i] == '\\' && i + 3 < in.size()) {
            bool ok = false;
            const int v = in.mid(i + 1, 3).toInt(&ok, 8);
            if (ok) { out += char(v); i += 3; continue; }
        }
        out += in[i];
    }
    return QString::fromUtf8(out);
}

QList<Mount> parseMounts(const QString &info) {
    QList<Mount> out;
    for (const QString &line : info.split('\n', Qt::SkipEmptyParts)) {
        const QStringList halves = line.split(" - ");
        if (halves.size() < 2) continue;
        const QStringList a = halves[0].split(' '), b = halves[1].split(' ');
        if (a.size() < 6 || b.size() < 2) continue;
        out.append({unescape(b[1]), unescape(a[4]), b[0], a[5].split(',').contains("ro")});
    }
    return out;
}

bool isNetwork(const QString &t) {
    static const QSet<QString> net{"cifs", "smb3", "nfs", "nfs4", "fuse.sshfs", "fuse.rclone", "9p", "davfs"};
    return net.contains(t.toLower());          // Windows says 9P of WSL's
}

static QString capital(QString s) {
    if (!s.isEmpty()) s[0] = s[0].toUpper();
    return s;
}

QList<Volume> parseVolumes(const QByteArray &json) {
    QList<Volume> out;
    const std::function<void(const QJsonObject &, bool)> walk = [&](const QJsonObject &d, bool above) {
        const bool removable = above || d["rm"].toBool() || d["hotplug"].toBool();
        const QString fs = d["fstype"].toString(), device = d["path"].toString();
        QStringList at;
        for (const QJsonValue &m : d["mountpoints"].toArray()) if (m.isString()) at << m.toString();
        const bool firmware = d["parttypename"].toString() == "EFI System" || at.contains("/boot") || at.contains("/efi") || at.contains("/boot/efi");
        if (!fs.isEmpty() && fs != "swap" && !(firmware && !removable) && !at.contains("[SWAP]")) {
            // the same disk mounted in many places (btrfs subvolumes) is one: the system's, or the shortest
            std::sort(at.begin(), at.end(), [](const QString &a, const QString &b) { return a.size() < b.size(); });
            Volume v;
            v.device = device;
            v.type = fs;
            v.size = d["size"].toVariant().toLongLong();
            v.removable = removable;
            v.mounted = !at.isEmpty();
            v.path = at.value(0);
            const QString name = v.path.section('/', -1);
            v.label = v.path == "/" ? "System" : !name.isEmpty() ? capital(name) : d["label"].toString();
            if (v.label.isEmpty()) v.label = sizeText(v.size) + " disk";
            // not mounted: only what a click can mount
            const bool locked = fs == "crypto_LUKS" || fs == "BitLocker" || fs.endsWith("_member");
            if (v.mounted || (removable && !locked)) out.append(v);
        }
        for (const QJsonValue &c : d["children"].toArray()) walk(c.toObject(), removable);
    };
    for (const QJsonValue &d : QJsonDocument::fromJson(json).object()["blockdevices"].toArray()) walk(d.toObject(), false);
    return out;
}

QList<Root> networkPlaces(const QList<Mount> &mounts) {
    QMap<QString, QStringList> servers;
    for (const Mount &m : mounts) {
        if (!isNetwork(m.type)) continue;
        QString host = m.source;
        host = host.startsWith("//") ? host.mid(2).section('/', 0, 0) : host.section(':', 0, 0);
        if (!servers[host].contains(m.target)) servers[host] << m.target;
    }
    QList<Root> out;
    for (auto it = servers.cbegin(); it != servers.cend(); ++it) {
        QString path = it->constFirst();
        if (it->size() > 1) {          // the folder all of them are in
            for (const QString &t : *it)
                while (!under(t, path)) path = path.section('/', 0, -2).isEmpty() ? QString("/") : path.section('/', 0, -2);
            if (path == "/") {         // spread over the system: each its own
                for (const QString &t : *it) out.append({capital(t.section('/', -1)), t});
                continue;
            }
        }
        out.append({servers.size() == 1 ? "NAS" : it.key(), path});
    }
    return out;
}

QHash<QString, QString> gitTags(const QByteArray &z, const QString &prefix) {
    QHash<QString, QString> out;
    const QList<QByteArray> parts = z.split('\0');
    for (int i = 0; i < parts.size(); ++i) {
        if (parts[i].size() < 4) continue;
        const QByteArray code = parts[i].left(2);
        const QString path = QString::fromUtf8(parts[i].mid(3));
        if (code[0] == 'R' || code[0] == 'C') ++i;          // the old name follows
        if (code == "!!" || !path.startsWith(prefix)) continue;
        const QString rest = path.mid(prefix.size());
        const QString name = rest.section('/', 0, 0);
        if (name.isEmpty()) continue;
        const bool whole = rest == name || rest == name + '/';
        const QString tag = whole && (code == "??" || code[0] == 'A') ? "new" : "changed";
        if (!out.contains(name) || tag == "changed") out[name] = tag;
    }
    return out;
}

Letters lettersOf(const QByteArray &head) {
    if (head.startsWith("\xFF\xFE") && !head.startsWith(QByteArrayView("\xFF\xFE\0\0", 4))) return Letters::Utf16;
    if (head.startsWith("\xFE\xFF")) return Letters::Utf16Swapped;
    QStringDecoder utf8(QStringDecoder::Utf8);          // a letter cut by the end of the piece is no error
    const QString s = utf8.decode(head);
    return utf8.hasError() ? Letters::Latin : Letters::Utf8;
}

QString decoded(const QByteArray &data, Letters l) {
    QString s;
    if (l == Letters::Utf8) s = QString::fromUtf8(data);
    else if (l == Letters::Latin) s = QString::fromLatin1(data);
    else {
        s.resize(data.size() / 2);          // one for one, so that a place in the text is a place in the file
        for (qsizetype i = 0; i < s.size(); ++i) {
            const uchar a = uchar(data[i * 2]), b = uchar(data[i * 2 + 1]);
            s[i] = QChar(l == Letters::Utf16 ? ushort(b << 8 | a) : ushort(a << 8 | b));
        }
    }
    return s;
}

bool looksBinary(const QByteArray &head) {
    const QByteArray h = head.left(8192);
    const Letters l = lettersOf(h);
    return l == Letters::Utf16 || l == Letters::Utf16Swapped ? decoded(h, l).contains(QChar(0)) : h.contains('\0');
}

bool mostlyText(const QByteArray &head) {
    qsizetype zeros = 0, odd = 0;
    for (const char c : head) {
        if (!c) ++zeros;
        else if (uchar(c) < 32 && c != '\n' && c != '\r' && c != '\t') ++odd;
    }
    const qsizetype rest = head.size() - zeros;
    return rest > 0 && zeros <= head.size() / 2 && odd * 20 <= rest;
}

Line findInText(const QByteArray &data, const QString &query) {
    if (query.isEmpty() || looksBinary(data)) return {};
    const QString text = decoded(data, lettersOf(data));
    const qsizetype at = text.indexOf(query, 0, Qt::CaseInsensitive);
    if (at < 0) return {};
    const qsizetype from = at ? text.lastIndexOf('\n', at - 1) + 1 : 0;
    qsizetype to = text.indexOf('\n', at);
    if (to < 0) to = text.size();
    const qsizetype start = std::max(from, at - 60);          // the match stays in sight on a very long line
    return {true, int(QStringView(text).left(from).count('\n')) + 1, (start > from ? "…" : "") + text.mid(start, std::min<qsizetype>(to - start, 200)).trimmed()};
}

// ---- a text's colors: one pass over comments, strings, numbers and words, the same for every language

struct Lang { QStringList line; bool block = false, triple = false; };

static Lang language(const QString &suffix) {
    static const QSet<QString> hash{"py", "sh", "bash", "zsh", "yml", "yaml", "toml", "conf", "cfg", "rb", "pl", "service", "timer", "cmake", "r", "nix", "desktop", "rules", "env"};
    static const QSet<QString> slash{"c", "h", "cpp", "hpp", "cc", "cs", "js", "ts", "jsx", "tsx", "java", "rs", "go", "swift", "kt", "qml", "php", "css", "scss", "glsl", "frag", "vert", "json", "jsonc", "zig"};
    if (hash.contains(suffix)) return {{"#"}, false, suffix == "py"};
    if (slash.contains(suffix)) return {{"//"}, true};
    if (suffix == "lua" || suffix == "sql" || suffix == "hs") return {{"--"}};
    if (suffix == "ini" || suffix == "reg") return {{";", "#"}};
    if (suffix == "bat" || suffix == "cmd") return {{"rem ", "REM ", "::"}};
    return {};
}

QString highlight(const QString &text, const QString &suffix, const QVariantMap &colors) {
    static const QSet<QString> words{
        "and", "as", "async", "await", "auto", "bool", "break", "case", "catch", "char", "class", "const", "continue", "def", "default", "del", "delete", "do", "done", "double",
        "elif", "else", "end", "enum", "esac", "except", "export", "extends", "false", "False", "fi", "final", "finally", "float", "fn", "for", "from", "func", "function", "global",
        "if", "impl", "import", "in", "int", "interface", "is", "lambda", "let", "local", "long", "match", "mut", "namespace", "new", "nil", "None", "not", "null", "nullptr", "or",
        "override", "package", "pass", "pragma", "private", "property", "protected", "pub", "public", "raise", "readonly", "required", "return", "self", "Self", "short", "signal", "static", "struct", "super",
        "switch", "template", "then", "this", "throw", "true", "True", "try", "type", "typedef", "typename", "union", "unsigned", "use", "using", "var", "virtual", "void", "while", "with", "yield"};
    const Lang lang = language(suffix);
    const bool code = !lang.line.isEmpty();
    const auto clean = [](const QString &s) {
        QString h = s.toHtmlEscaped();
        h.replace('\t', "    ").replace("  ", "&nbsp;&nbsp;").replace("\n ", "\n&nbsp;").replace('\n', "<br>");
        return h;
    };
    const auto paint = [&](const QString &s, const char *key) { return "<font color=\"" + colors.value(key).toString() + "\">" + clean(s) + "</font>"; };
    if (!code) return clean(text);
    QString out, plain;
    const auto flush = [&] { out += clean(plain); plain.clear(); };
    QString before;          // the last word: what follows def, class or function is a name
    const qsizetype n = text.size();
    for (qsizetype i = 0; i < n;) {
        const QChar c = text[i];
        const auto at = [&](const QString &s) { return QStringView(text).mid(i).startsWith(s); };
        bool comment = false;
        for (const QString &l : lang.line) comment = comment || (at(l) && (l != "#" || i == 0 || text[i - 1].isSpace()) && (l.size() < 3 || i == 0 || text[i - 1] == '\n'));
        if (comment || (lang.block && at("/*"))) {
            qsizetype e = comment ? text.indexOf('\n', i) : text.indexOf("*/", i + 2);
            e = e < 0 ? n : comment ? e : e + 2;
            flush();
            out += paint(text.mid(i, e - i), "comment");
            i = e;
        } else if (c == '"' || c == '\'' || (c == '`' && lang.block)) {
            const QString quote = lang.triple && (at("\"\"\"") || at("'''")) ? QString(3, c) : QString(c);
            qsizetype e = i + quote.size();
            while (e < n && !QStringView(text).mid(e).startsWith(quote)) {
                if (text[e] == '\n' && quote.size() == 1 && c != '`') break;
                e += text[e] == '\\' ? 2 : 1;
            }
            e = std::min(n, e < n && text[e] == '\n' && quote.size() == 1 ? e : e + quote.size());
            flush();
            out += paint(text.mid(i, e - i), "string");
            i = e;
        } else if (c.isLetter() || c == '_') {
            qsizetype e = i;
            while (e < n && (text[e].isLetterOrNumber() || text[e] == '_')) ++e;
            const QString w = text.mid(i, e - i);
            const bool named = before == "def" || before == "class" || before == "function" || before == "fn" || before == "struct" || before == "func";
            if (words.contains(w)) { flush(); out += paint(w, "keyword"); }
            else if (named) { flush(); out += paint(w, "name"); }
            else plain += w;
            before = w;
            i = e;
        } else if (c.isDigit()) {
            qsizetype e = i;
            while (e < n && (text[e].isLetterOrNumber() || text[e] == '.')) ++e;
            flush();
            out += paint(text.mid(i, e - i), "number");
            i = e;
        } else {
            if (!c.isSpace()) before.clear();
            plain += c;
            ++i;
        }
    }
    flush();
    return out;
}

}  // namespace files
