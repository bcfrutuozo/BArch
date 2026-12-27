#include "text.h"
#include "core.h"

#include <QDate>
#include <QDir>
#include <QRegularExpression>
#include <QUrl>

namespace notes {

using Re = QRegularExpression;

static QString bare(QString line) {          // without the marks
    static const Re lead("^\\s*(#{1,6}\\s+|>\\s*|[-*+]\\s+(\\[[ xX]\\]\\s+)?|\\d+[.)]\\s+)"), link("!?\\[([^\\]]*)\\]\\([^)]*\\)"), marks("\\*\\*|__|~~|`|\\[\\[|\\]\\]|(?<!\\w)[*_](?=\\S)|(?<=\\S)[*_](?!\\w)");
    line.remove(lead);
    line.replace(link, "\\1");
    line.remove(marks);
    return line.simplified();
}
QString titleOf(const QString &text, const QString &file) {
    for (const QString &line : text.split('\n')) { const QString b = bare(line); if (!b.isEmpty() && b != "---") return b.left(120); }
    return file;
}
QString fileFor(const QString &title) {
    static const Re bad("[\\\\/:*?\"<>|#^\\[\\]\\x00-\\x1f]");
    QString s = title;
    s.replace(bad, " ");
    s = s.simplified().left(80).trimmed();
    while (s.startsWith('.')) s.remove(0, 1);
    while (s.endsWith('.') || s.endsWith(' ')) s.chop(1);
    static const Re device("^(con|prn|aux|nul|com\\d|lpt\\d)$", Re::CaseInsensitiveOption);
    if (device.match(s).hasMatch()) s += " note";
    return s.isEmpty() ? "New note" : s;
}
bool found(const QString &folded, const QString &query) {
    for (const QString &w : files::fold(query).split(' ', Qt::SkipEmptyParts)) if (!folded.contains(w)) return false;
    return true;
}
QString excerpt(const QString &text, const QString &query) {
    const QStringList lines = text.split('\n');
    const QStringList words = files::fold(query).split(' ', Qt::SkipEmptyParts);
    if (!words.isEmpty()) {
        for (const QString &line : lines) {
            const QString b = bare(line), f = files::fold(b);
            for (const QString &w : words) if (const qsizetype at = f.indexOf(w); at >= 0) { const qsizetype from = std::max<qsizetype>(0, at - 30); return (from ? "…" : "") + b.mid(from, 140); }
        }
    }
    QString out;
    bool title = true;
    for (const QString &line : lines) {
        const QString b = bare(line);
        if (b.isEmpty() || b.startsWith("```")) continue;
        if (title) { title = false; continue; }
        out += (out.isEmpty() ? "" : "  ") + b;
        if (out.size() > 140) break;
    }
    return out.left(140);
}
static QString noCode(const QString &text) {          // code has its own # and [[
    static const Re fence("```.*?(```|\\z)", Re::DotMatchesEverythingOption), inlined("`[^`\\n]*`");
    QString s = text;
    s.replace(fence, "\n");
    return s.replace(inlined, " ");
}
QStringList tagsOf(const QString &text) {
    static const Re tag("(?<![\\w#/&\\]\\)])#([\\p{L}][\\p{L}\\p{N}_/-]*)", Re::UseUnicodePropertiesOption);
    QStringList out;
    for (auto i = tag.globalMatch(noCode(text)); i.hasNext();) { const QString t = i.next().captured(1).toLower(); if (!out.contains(t)) out << t; }
    return out;
}
QStringList linksOf(const QString &text) {
    static const Re link("\\[\\[([^\\]\\n|]+)(\\|[^\\]\\n]*)?\\]\\]");
    QStringList out;
    for (auto i = link.globalMatch(noCode(text)); i.hasNext();) { const QString t = i.next().captured(1).trimmed(); if (!out.contains(t)) out << t; }
    return out;
}
QString relink(const QString &text, const QString &from, const QString &to) {
    QString s = text;
    const Re link("\\[\\[" + Re::escape(from) + "(\\|[^\\]\\n]*)?\\]\\]", Re::CaseInsensitiveOption);
    QString safe = to;
    return s.replace(link, "[[" + safe.replace('\\', "\\\\") + "\\1]]");
}
Tasks tasksOf(const QString &text) {
    static const Re task("^\\s*[-*+] \\[([ xX])\\]", Re::MultilineOption);
    Tasks t;
    for (auto i = task.globalMatch(noCode(text)); i.hasNext();) { ++t.all; if (i.next().captured(1) != " ") ++t.done; }
    return t;
}

// every line outside ``` with where it starts
template <class F> static void eachLine(const QString &text, F f) {
    bool code = false;
    int n = 0, at = 0;
    for (const QString &line : text.split('\n')) {
        const bool fence = line.trimmed().startsWith("```");
        if (fence) code = !code; else if (!code) f(n, at, line);
        ++n;
        at += int(line.size()) + 1;
    }
}
static const Re &opened() { static const Re r("^(\\s*[-*+] \\[) (\\]\\s*)(.*)$"); return r; }
QList<Task> openTasks(const QString &text) {
    static const Re day("\\b(\\d{4}-\\d\\d-\\d\\d)\\b");
    QList<Task> out;
    eachLine(text, [&](int n, int, const QString &line) {
        const auto m = opened().match(line);
        if (!m.hasMatch() || m.captured(3).trimmed().isEmpty()) return;
        const QString d = day.match(line).captured(1);
        out << Task{n, bare(line), QDate::fromString(d, Qt::ISODate).isValid() ? d : QString()};
    });
    return out;
}
QString ticked(const QString &text, int line, const QString &task) {
    QStringList l = text.split('\n');
    if (line < 0 || line >= l.size()) return {};
    const auto m = opened().match(l[line]);
    if (!m.hasMatch() || bare(l[line]) != task) return {};
    l[line] = m.captured(1) + 'x' + m.captured(2) + m.captured(3);
    return l.join('\n');
}
QList<Heading> headings(const QString &text) {
    static const Re head("^(#{1,6})\\s+(\\S.*)$");
    QList<Heading> out;
    eachLine(text, [&](int, int at, const QString &line) { if (const auto m = head.match(line); m.hasMatch()) out << Heading{int(m.capturedLength(1)), at, bare(line)}; });
    return out;
}
static QChar plain(QChar c) {          // one for one, so that places stay places
    const QString d = c.decomposition();
    return (d.isEmpty() || c.decompositionTag() != QChar::Canonical ? c : d[0]).toLower();
}
QList<int> places(const QString &text, const QString &what) {
    QList<int> out;
    if (what.isEmpty()) return out;
    QString a = text, b = what;
    for (QChar &c : a) c = plain(c);
    for (QChar &c : b) c = plain(c);
    for (qsizetype at = a.indexOf(b); at >= 0; at = a.indexOf(b, at + b.size())) out << int(at);
    return out;
}
QString rebase(const QString &text, const QString &from, const QString &to) {
    static const Re link("(\\]\\()([^)\\s]+)(?=[)\\s])"), other("^([a-z][a-z0-9+.-]*:|/|#)", Re::CaseInsensitiveOption);
    QString out;
    qsizetype last = 0;
    for (auto i = link.globalMatch(text); i.hasNext();) {
        const auto m = i.next();
        if (other.match(m.captured(2)).hasMatch()) continue;
        const QString file = QDir::cleanPath(from + '/' + QUrl::fromPercentEncoding(m.captured(2).toUtf8()));
        out += text.mid(last, m.capturedStart(2) - last) + QString::fromLatin1(QUrl::toPercentEncoding(QDir(to).relativeFilePath(file), "/"));
        last = m.capturedEnd(2);
    }
    return out + text.mid(last);
}

// ---- edits
static int lineStart(const QString &t, int at) { return at <= 0 ? 0 : int(t.lastIndexOf('\n', at - 1)) + 1; }
static int lineEnd(const QString &t, int at) { const qsizetype e = t.indexOf('\n', at); return int(e < 0 ? t.size() : e); }

Edit enter(const QString &text, int cursor) {
    static const Re item("^(\\s*)([-*+]|\\d+[.)]|>)( \\[[ xX]\\])? ");
    const int a = lineStart(text, cursor), b = lineEnd(text, cursor);
    const QString line = text.mid(a, b - a);
    const auto m = item.match(line);
    if (!m.hasMatch() || cursor < a + m.capturedLength()) return {};
    if (line.mid(m.capturedLength()).trimmed().isEmpty()) return {a, b, "", a, -1, true};
    QString mark = m.captured(2);
    if (mark[0].isDigit()) mark = QString::number(mark.chopped(1).toInt() + 1) + mark.back();
    const QString with = "\n" + m.captured(1) + mark + (m.captured(3).isEmpty() ? " " : " [ ] ");
    return {cursor, cursor, with, cursor + int(with.size()), -1, true};
}
Edit indent(const QString &text, int from, int to, bool back) {
    const int a = lineStart(text, from), b = lineEnd(text, to > from && text[to - 1] == '\n' ? to - 1 : to);
    static const Re item("^\\s*([-*+]|\\d+[.)]) ");
    const bool many = text.mid(from, to - from).contains('\n');
    if (!back && !many && !item.match(text.mid(a, b - a)).hasMatch()) return {from, to, "    ", from + 4, -1, true};
    QStringList lines = text.mid(a, b - a).split('\n');
    int first = 0;
    for (int i = 0; i < lines.size(); ++i) {
        int by = 0;
        if (!back) { if (!lines[i].isEmpty() || !many) { lines[i].prepend("    "); by = 4; } }
        else while (by > -4 && !lines[i].isEmpty() && (lines[i][0] == ' ' || lines[i][0] == '\t')) { const bool tab = lines[i][0] == '\t'; lines[i].remove(0, 1); --by; if (tab) break; }
        if (i == 0) first = by;
    }
    const QString with = lines.join('\n');
    return {a, b, with, many ? a : std::max(a, from + first), many ? a + int(with.size()) : -1, true};
}
Edit tick(const QString &text, int cursor) {
    const int a = lineStart(text, cursor), b = lineEnd(text, cursor);
    const QString line = text.mid(a, b - a);
    static const Re task("^(\\s*[-*+] \\[)([ xX])(\\])"), item("^(\\s*)([-*+] )?");
    if (const auto m = task.match(line); m.hasMatch()) { const int at = a + int(m.capturedStart(2)); return {at, at + 1, m.captured(2) == " " ? "x" : " ", cursor, -1, true}; }
    const auto m = item.match(line);
    const QString with = m.captured(1) + "- [ ] ";
    return {a, a + int(m.capturedLength()), with, std::max(a, cursor - int(m.capturedLength())) + int(with.size()), -1, true};
}
Edit wrap(const QString &text, int from, int to, const QString &mark) {
    const int n = int(mark.size());
    if (from >= n && text.mid(from - n, n) == mark && text.mid(to, n) == mark) return {from - n, to + n, text.mid(from, to - from), from - n, to - n, true};
    return {from, to, mark + text.mid(from, to - from) + mark, from + n, to + n, true};
}
Edit heading(const QString &text, int cursor) {
    const int a = lineStart(text, cursor), b = lineEnd(text, cursor);
    static const Re h("^(#{0,6})(\\s*)");
    const auto m = h.match(text.mid(a, b - a));
    const int was = int(m.capturedLength(1)), now = was >= 3 ? 0 : was + 1;
    const QString with = now ? QString(now, '#') + ' ' : QString();
    return {a, a + int(m.capturedLength()), with, std::max(a, cursor - int(m.capturedLength())) + int(with.size()), -1, true};
}

}  // namespace notes
