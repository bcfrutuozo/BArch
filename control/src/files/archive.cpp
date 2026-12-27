#include "archive.h"

#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QMutex>
#include <QProcess>
#include <QRegularExpression>
#include <QSet>

namespace files {

static const QRegularExpression &ending() {
    static const QRegularExpression rx("\\.(zip|7z|rar|iso|tar|tgz|tbz2?|txz|tzst|cbz|cbr|(tar\\.(gz|bz2|xz|zst|lz4|lzma|Z)))$", QRegularExpression::CaseInsensitiveOption);
    return rx;
}
bool isArchive(const QString &name) { return ending().match(name).hasMatch(); }
QString archiveStem(const QString &name) { const auto m = ending().match(name); return m.hasMatch() && m.capturedStart() > 0 ? name.left(m.capturedStart()) : name; }

Within within(const QString &path) {
    // the longest beginning that is a file with such a name
    for (qsizetype at = path.size(); at > 0; at = path.lastIndexOf('/', at - 1)) {
        const QString head = path.left(at);
        if (isArchive(head) && QFileInfo(head).isFile()) return {head, path.mid(at + 1)};
        if (at < path.size() && QFileInfo::exists(head)) break;          // from here up everything is there
    }
    return {};
}

static QString unescape(const QString &s) {
    if (!s.contains('\\')) return s;
    QByteArray out;
    const QByteArray in = s.toUtf8();
    for (qsizetype i = 0; i < in.size(); ++i) {
        if (in[i] != '\\' || i + 1 >= in.size()) { out += in[i]; continue; }
        const char c = in[++i];
        if (c >= '0' && c <= '3' && i + 2 < in.size()) { out += char((c - '0') << 6 | (in[i + 1] - '0') << 3 | (in[i + 2] - '0')); i += 2; }
        else out += c == 'n' ? '\n' : c == 't' ? '\t' : c == 'r' ? '\r' : c == 'a' ? '\a' : c == 'b' ? '\b' : c == 'f' ? '\f' : c == 'v' ? '\v' : c;
    }
    return QString::fromUtf8(out);
}

QList<Packed> parseTar(const QByteArray &list, const QDate &today) {
    static const QRegularExpression rx("^([-dlhbcpsD])\\S{9,10}\\s+\\d+\\s+.+?\\s+(\\d+|\\d+,\\d+)\\s+(Jan|Feb|Mar|Apr|May|Jun|Jul|Aug|Sep|Oct|Nov|Dec)\\s+(\\d+)\\s+(\\d\\d:\\d\\d|\\d{4}) (.*)$");
    static const QStringList months{"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    QList<Packed> out;
    QSet<QString> seen;
    for (const QString &line : QString::fromUtf8(list).split('\n', Qt::SkipEmptyParts)) {
        const auto m = rx.match(line);
        if (!m.hasMatch()) continue;
        Packed p;
        p.dir = m.captured(1) == "d";
        p.link = m.captured(1) == "l";
        QString name = m.captured(6);
        if (p.link) name = name.section(" -> ", 0, 0);
        else if (const qsizetype to = name.indexOf(" link to "); to > 0 && m.captured(1) == "h") name = name.left(to);
        // an absolute name, or one that climbs out, comes in here like the rest: that is also how it is taken out
        QStringList parts;
        for (const QString &part : unescape(name).split('/', Qt::SkipEmptyParts)) if (part != "." && part != "..") parts << part;
        p.name = parts.join('/');
        if (p.name.isEmpty() || seen.contains(p.name)) continue;
        p.size = m.captured(2).toLongLong();
        const int month = int(months.indexOf(m.captured(3))) + 1, day = m.captured(4).toInt();
        if (m.captured(5).contains(':')) {          // of the last half year or so: the year is not said
            QDate d(today.year(), month, day);
            if (d > today.addDays(180)) d = d.addYears(-1);
            else if (d < today.addDays(-190)) d = d.addYears(1);
            p.modified = QDateTime(d, QTime::fromString(m.captured(5), "HH:mm"));
        } else p.modified = QDateTime(QDate(m.captured(5).toInt(), month, day), QTime(0, 0));
        for (qsizetype i = 1; i < parts.size(); ++i) {
            const QString up = parts.mid(0, i).join('/');
            if (seen.contains(up)) continue;
            seen.insert(up);
            out.append({up, true, false, 0, p.modified});
        }
        seen.insert(p.name);
        out.append(p);
    }
    return out;
}

QString tarProgram() {
#ifdef Q_OS_WIN
    return qEnvironmentVariable("SystemRoot") + "/System32/tar.exe";
#else
    return "bsdtar";
#endif
}

void quiet(QProcess &p) {
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert("LC_ALL", "C.UTF-8");
    p.setProcessEnvironment(env);
#ifndef Q_OS_WIN
    p.setUnixProcessParameters(QProcess::UnixProcessFlag::CreateNewSession);
#endif
}

QString tarPattern(const QString &name) {
    QString s;
    for (const QChar c : name) { if (QStringLiteral("*?[]\\").contains(c)) s += '\\'; s += c; }
    return s;
}

bool wantsPassword(const QString &error) {
    static const QRegularExpression rx("passphrase|encrypted|wrong password|password", QRegularExpression::CaseInsensitiveOption);
    return rx.match(error).hasMatch();
}

QList<Packed> packedList(const QString &file, QString *error, const std::atomic<bool> &stop) {
    struct Known { QString key; QList<Packed> list; };
    static QMutex lock;
    static QList<Known> known;
    const QFileInfo f(file);
    const QString key = file + '|' + QString::number(f.size()) + '|' + QString::number(f.lastModified().toMSecsSinceEpoch());
    {
        const QMutexLocker held(&lock);
        for (const Known &k : std::as_const(known)) if (k.key == key) return k.list;
    }
    QProcess p;
    quiet(p);
    p.start(tarProgram(), {"-tvf", QDir::toNativeSeparators(file)});
    QByteArray out;
    if (!p.waitForStarted(5000)) { *error = "bsdtar is not installed: it is what reads archives"; return {}; }
    p.closeWriteChannel();
    while (p.state() != QProcess::NotRunning) {
        p.waitForFinished(100);
        out += p.readAllStandardOutput();
        if (stop) { p.kill(); p.waitForFinished(1000); return {}; }
    }
    out += p.readAllStandardOutput();
    const QList<Packed> list = parseTar(out, QDate::currentDate());
    if (p.exitCode() != 0 && list.isEmpty()) {
        const QString why = QString::fromUtf8(p.readAllStandardError()).section('\n', 0, 0).remove("bsdtar: ");
        *error = wantsPassword(why) ? QString("What is inside only shows with its password: “Extract everything” asks for it") : "This archive could not be read. " + why;
        return {};
    }
    const QMutexLocker held(&lock);
    known.prepend({key, list});
    while (known.size() > 4) known.removeLast();
    return list;
}

QList<Packed> packedIn(const QList<Packed> &all, const QString &inside) {
    QList<Packed> out;
    const QString start = inside.isEmpty() ? QString() : inside + '/';
    for (const Packed &p : all) {
        if (!p.name.startsWith(start) || p.name.indexOf('/', start.size()) >= 0 || p.name.size() == start.size()) continue;
        out.append(p);
        out.last().name = p.name.mid(start.size());
    }
    return out;
}

}  // namespace files
