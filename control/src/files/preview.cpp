#include "preview.h"
#include "core.h"
#include "icons.h"

#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QProcess>

namespace files {

static QString duration(double s) {
    const int t = qRound(s);
    return t >= 3600 ? QString("%1:%2:%3").arg(t / 3600).arg(t / 60 % 60, 2, 10, QChar('0')).arg(t % 60, 2, 10, QChar('0'))
                     : QString("%1:%2").arg(t / 60).arg(t % 60, 2, 10, QChar('0'));
}

// the next piece of a text, up to the end of a line
static QString piece(QFile &file, qint64 most, int lines, Letters letters) {
    const bool wide = letters == Letters::Utf16 || letters == Letters::Utf16Swapped;
    const qint64 start = file.pos();
    const QByteArray data = file.read(most);          // `most` is even: no letter of two bytes is cut
    const QString all = wide ? decoded(data, letters) : QString();
    const qsizetype size = wide ? all.size() : data.size();
    const auto ends = [&](qsizetype at) { return wide ? all[at] == '\n' : data[at] == '\n'; };
    qsizetype end = size;
    if (lines > 0) for (qsizetype at = 0, n = 0; at < size; ++at) if (ends(at) && ++n == lines) { end = at + 1; break; }
    if (end == size && !file.atEnd()) {
        qsizetype line = size - 1;
        while (line >= 0 && !ends(line)) --line;
        if (line >= 0) end = line + 1;
        else if (letters == Letters::Utf8) while (end > 0 && (uchar(data[end - 1]) & 0xC0) == 0x80 && size - end < 4) --end;          // not in the middle of a letter
    }
    if (end < size) file.seek(start + (wide ? end * 2 : end));
    QString s = wide ? all.first(end) : decoded(data.first(end), letters);
    if (start == 0 && s.startsWith(QChar(0xFEFF))) s.remove(0, 1);
    return s.remove('\r').remove(QChar(0));
}

static QVariantMap describe(const QString &path, const QVariantMap &colors) {
    const QFileInfo f(path);
    QVariantMap out;
    QVariantList facts;
    const auto fact = [&](const char *k, const QString &v) { if (!v.isEmpty()) facts.append(QVariantMap{{"k", k}, {"v", v}}); };
    if (!f.exists() && !f.isSymLink()) return out;
    const bool dir = f.isDir();
    const Look look = dir ? folderLook(path) : fileLook(f.fileName());
    const QString kind = dir ? QString("folder") : kindOf(f.fileName());
    out = {{"path", path}, {"name", f.fileName().isEmpty() ? path : f.fileName()}, {"kind", kind}, {"icon", look.icon}, {"glyph", look.glyph}, {"stamp", f.lastModified().toSecsSinceEpoch()}};
    out["locked"] = f.isFile() && !f.isWritable() && editable(path);          // a text only root may change
    QString type = look.type;
    if (!type.isEmpty()) type[0] = type[0].toUpper();
    fact("Type", type);
    if (!dir) fact("Size", sizeText(f.size()));
    if (f.isSymLink()) fact("Link to", f.symLinkTarget());
    if (dir) {
        int dirs = 0, plain = 0;
        for (QDirIterator it(path, QDir::AllEntries | QDir::NoDotAndDotDot | QDir::System | QDir::Hidden); it.hasNext();) { it.next(); ++(it.fileInfo().isDir() ? dirs : plain); }
        fact("Folders", QString::number(dirs));
        fact("Files", QString::number(plain));
    } else if (kind == "image") {
        const QSize s = QImageReader(path).size();
        if (s.isValid()) fact("Dimensions", QString("%1 × %2").arg(s.width()).arg(s.height()));
    } else if (kind == "video" || kind == "audio") {
        QProcess p;
        p.start("ffprobe", {"-v", "error", "-show_format", "-show_streams", "-of", "json", "file:" + path});
        if (p.waitForFinished(6000)) {
            const QJsonObject o = QJsonDocument::fromJson(p.readAllStandardOutput()).object();
            const double s = o["format"]["duration"].toString().toDouble();
            if (s > 0) fact("Length", duration(s));
            for (const QJsonValue &v : o["streams"].toArray()) {
                if (v["codec_type"] == "video" && kind == "video") {
                    fact("Dimensions", QString("%1 × %2").arg(v["width"].toInt()).arg(v["height"].toInt()));
                    const QString transfer = v["color_transfer"].toString();
                    fact("Video", v["codec_name"].toString().toUpper() + (transfer == "smpte2084" || transfer == "arib-std-b67" ? "  HDR" : ""));
                    break;
                }
                if (v["codec_type"] == "audio" && kind == "audio") {
                    fact("Audio", v["codec_name"].toString().toUpper() + "  " + QString::number(v["sample_rate"].toString().toDouble() / 1000) + " kHz");
                    break;
                }
            }
            const QJsonObject tags = o["format"]["tags"].toObject();
            for (const char *k : {"artist", "ARTIST"}) if (tags.contains(QLatin1String(k))) { fact("Artist", tags[QLatin1String(k)].toString()); break; }
            for (const char *k : {"album", "ALBUM"}) if (tags.contains(QLatin1String(k))) { fact("Album", tags[QLatin1String(k)].toString()); break; }
        }
    } else if (f.isFile() && (kind == "text" || kind == "other") && f.size() == 0) {
        out["note"] = "This file is empty";
    } else if (f.isFile() && (kind == "text" || kind == "other")) {          // a file of no known type may still be a text
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) out["note"] = file.errorString();          // Windows holds the memory's file and some logs
        else {
            const QByteArray head = file.read(48 << 10);
            const bool plain = !looksBinary(head);
            if (!plain && !(kind == "text" && mostlyText(head))) out["note"] = "Not a text: nothing to show";
            else {
                const Letters letters = lettersOf(head);
                if (plain) out["kind"] = "text";
                out["letters"] = int(letters);
                if (f.size() < (8 << 20)) {
                    qsizetype lines = head.count('\n');
                    QByteArray last = head;
                    while (!file.atEnd()) { last = file.read(1 << 20); if (last.isEmpty()) break; lines += last.count('\n'); }
                    fact("Lines", QLocale::c().toString(qlonglong(lines + (last.endsWith('\n') ? 0 : 1))));
                }
                file.seek(0);
                const QString text = piece(file, 48 << 10, 400, letters);
                out["next"] = file.pos();
                out["size"] = f.size();
                // fstab, crypttab: no extension, and their comments still are
                const bool bare = f.suffix().isEmpty() && (text.startsWith('#') || text.contains("\n#"));
                out["look"] = bare ? QString("conf") : f.suffix().toLower();
                out["html"] = highlight(text, out["look"].toString(), colors);
            }
        }
    }
    fact("Modified", whenText(f.lastModified(), QDateTime::currentDateTime()));
#ifndef Q_OS_WIN
    fact("Owner", f.owner() + (f.isWritable() ? "" : "  (read-only for you)"));
#endif
    out["facts"] = facts;
    return out;
}

void Preview::setPath(const QString &path) {
    if (path == m_path) return;
    m_path = path;
    emit pathChanged();
    read();
}

void Preview::read() {
    const JobPtr job = renew(m_job);
    if (m_more) m_more->stopped = true;
    m_more.reset();
    if (m_path.isEmpty()) {
        m_info.clear();
        m_pages.clear();
        m_next = m_size = 0;
        emit infoChanged();
        emit pagesChanged();
        return;
    }
    pool()->start([this, job, path = m_path, colors = m_colors] {
        const QVariantMap info = describe(path, colors);
        Job::deliver(job, [this, info] {
            m_info = info;
            m_pages = info.contains("html") ? QStringList{info["html"].toString()} : QStringList();
            m_look = info["look"].toString();
            m_letters = info["letters"].toInt();
            m_next = info["next"].toLongLong();
            m_size = info["size"].toLongLong();
            emit infoChanged();
            emit pagesChanged();
        });
    });
}

QString Preview::rest() const { return m_next < m_size ? sizeText(m_size - m_next) : QString(); }

void Preview::more() {
    if (m_more || m_next >= m_size) return;          // one at a time
    const JobPtr job = renew(m_more);
    pool()->start([this, job, path = m_path, at = m_next, look = m_look, letters = Letters(m_letters), colors = m_colors] {
        QFile file(path);
        QString html;
        qint64 next = 0;
        if (file.open(QIODevice::ReadOnly) && file.seek(at)) {
            QString data = piece(file, 96 << 10, 0, letters);
            if (data.endsWith('\n') && !file.atEnd()) data.chop(1);          // the next piece is a block of its own
            html = highlight(data, look, colors);
            next = file.pos();
        }
        Job::deliver(job, [this, html, next, at] {
            m_more.reset();
            if (next <= at) m_next = m_size; else { m_next = next; m_pages << html; }
            emit pagesChanged();
        });
    });
}

}  // namespace files
