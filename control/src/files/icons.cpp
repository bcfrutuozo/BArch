#include "icons.h"
#include "core.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QMimeDatabase>
#include <QMutex>
#include <QStandardPaths>

namespace files {

static const QString theme = "/usr/share/icons/Papirus/64x64/";

QMimeType mimeOf(const QString &name) { return QMimeDatabase().mimeTypeForFile(name, QMimeDatabase::MatchExtension); }

static QString glyph(uint code) { return QString::fromUcs4(reinterpret_cast<const char32_t *>(&code), 1); }

Look folderLook(const QString &path) {
    static const QHash<QString, QPair<QString, uint>> special = [] {
        QHash<QString, QPair<QString, uint>> m;
        const auto put = [&](QStandardPaths::StandardLocation l, const char *icon, uint g) { m.insert(QStandardPaths::writableLocation(l), {icon, g}); };
        put(QStandardPaths::DownloadLocation, "-download", 0xF024D);
        put(QStandardPaths::DocumentsLocation, "-documents", 0xF0C82);
        put(QStandardPaths::PicturesLocation, "-pictures", 0xF024F);
        put(QStandardPaths::MoviesLocation, "-videos", 0xF19FA);
        put(QStandardPaths::MusicLocation, "-music", 0xF1359);
        m.insert(QDir::homePath(), {"-home", 0xF10B5});
        return m;
    }();
    static const bool have = QFile::exists(theme + "places/folder-violet.svg");
    const auto s = special.value(path);
    // the home is a user-*, not a folder-*
    return {have ? QString(s.first == "-home" ? "places/user-%1" : "places/folder-%1") + s.first + ".svg" : QString(), glyph(s.second ? s.second : 0xF024B), "Folder"};
}

QString kindOf(const QString &name) {
    const QMimeType m = mimeOf(name);
    const QString n = m.name();
    if (n.startsWith("image/")) return "image";
    if (n.startsWith("video/") && !name.endsWith(".ts")) return "video";          // .ts is TypeScript here far more often
    if (n.startsWith("audio/")) return "audio";
    if (n == "application/pdf") return "pdf";
    static const QStringList packed{"zip", "7z", "rar", "gz", "xz", "zst", "bz2", "tar", "tgz", "iso"};
    if (packed.contains(name.section('.', -1).toLower())) return "archive";
    if (m.inherits("text/plain") || name.endsWith(".ts")) return "text";
    return "other";
}

bool editable(const QString &path) {
    const QFileInfo f(path);
    if (!f.isFile()) return false;          // reading a pipe or a device would wait for ever
    const QString kind = kindOf(f.fileName());
    if (kind != "text" && kind != "other") return false;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return true;
    return !looksBinary(file.read(8192));
}

Look fileLook(const QString &name) {
    static QMutex lock;
    static QHash<QString, Look> known;
    const QMimeType m = mimeOf(name);
    const QString suffix = name.section('.', -1).toLower(), key = m.name() + '|' + (suffix == "ts" ? suffix : QString()) + '|' + (name.contains('.') ? suffix : QString());
    const QMutexLocker held(&lock);
    if (const auto it = known.constFind(key); it != known.cend()) return *it;
    Look l;
    for (const QString &icon : {m.iconName(), m.genericIconName(), QString("text-x-generic")})
        if (l.icon.isEmpty() && QFile::exists(theme + "mimetypes/" + icon + ".svg")) l.icon = "mimetypes/" + icon + ".svg";
    static const QHash<QString, uint> glyphs{{"image", 0xF021F}, {"video", 0xF022B}, {"audio", 0xF0223}, {"pdf", 0xF0226}, {"archive", 0xF05C4}, {"text", 0xF09EE}, {"other", 0xF0214}};
    l.glyph = glyph(glyphs.value(kindOf(name)));
    l.type = m.isDefault() ? (suffix.isEmpty() || !name.contains('.') ? QString("File") : suffix.toUpper() + " file") : m.comment();
    known.insert(key, l);
    return l;
}

}  // namespace files
