#include "thumbs.h"
#include "background.h"
#include "icons.h"
#include "picture.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QImageReader>
#include <QProcess>
#include <QUuid>

namespace files {

static constexpr int kSide = 512;          // of a kept one
static QString folder() { return QDir::homePath() + "/.cache/barch/files/thumbs"; }

static QImage readImage(const QString &path, const QSize &want) {
    static const QStringList others{"heic", "heif", "avif", "jxl", "cr2", "cr3", "nef", "arw", "dng", "orf", "rw2", "raf", "pef", "srw"};          // not Qt's own
    if (others.contains(path.section('.', -1).toLower())) return picture::load(path, nullptr, std::max(want.width(), want.height()));
    QImageReader r(path);
    r.setAutoTransform(true);
    r.setDecideFormatFromContent(true);
    const QSize s = r.size();
    if (s.isValid() && want.isValid() && (s.width() > want.width() || s.height() > want.height())) r.setScaledSize(s.scaled(want, Qt::KeepAspectRatio));
    return r.read();
}

// a frame or a page, by a program: "file:" and "--" keep a name from being taken for an option or an address
static bool shoot(const QString &path, const QString &kind, const QString &out, int side) {
    const auto run = [](const QString &program, const QStringList &args) {
        QProcess p;
        p.start(program, args);
        if (p.waitForFinished(20000)) return p.exitCode() == 0;
        p.kill();
        p.waitForFinished(1000);
        return false;
    };
    const QString fit = QString("scale='min(%1,iw)':-2").arg(side);
    if (kind == "video") {          // three seconds in: the first frame is often black; a shorter one from its start
        for (const char *at : {"3", "0"})
            if (run("ffmpeg", {"-v", "error", "-y", "-ss", at, "-i", "file:" + path, "-frames:v", "1", "-vf", fit, "-f", "image2", "-c:v", "png", "file:" + out}) && QFileInfo(out).size() > 0) return true;
        return false;
    }
    if (kind == "audio") return run("ffmpeg", {"-v", "error", "-y", "-i", "file:" + path, "-an", "-frames:v", "1", "-vf", fit, "-f", "image2", "-c:v", "png", "file:" + out});          // its cover
    if (!run("pdftoppm", {"-png", "-singlefile", "-scale-to", QString::number(side), "--", path, out})) return false;
    return QFile::rename(out + ".png", out);
}

static QImage make(const QString &path, const QSize &want) {
    const QFileInfo f(path);
    const QString kind = kindOf(f.fileName());
    const int side = std::max(want.width(), want.height());
    const bool program = kind == "video" || kind == "audio" || kind == "pdf";
    if (!program && (kind != "image" || side > kSide || f.size() < 200000)) return kind == "image" ? readImage(path, want) : QImage();
    const int kept = side > kSide ? 2048 : kSide;
    const QByteArray key = QCryptographicHash::hash((path + '|' + QString::number(f.lastModified().toMSecsSinceEpoch()) + '|' + QString::number(f.size()) + '|' + QString::number(kept)).toUtf8(), QCryptographicHash::Sha1).toHex();
    const QString file = folder() + '/' + QString::fromLatin1(key) + ".png";
    if (QFileInfo::exists(file)) {
        QFile seen(file);          // still of use
        if (seen.open(QIODevice::ReadWrite)) seen.setFileTime(QDateTime::currentDateTime(), QFileDevice::FileModificationTime);
        return readImage(file, want);
    }
    QDir().mkpath(folder());
    QFile::setPermissions(folder(), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    const QString part = file + '.' + QUuid::createUuid().toString(QUuid::Id128);
    const bool made = program ? shoot(path, kind, part, kept) : readImage(path, {kSide, kSide}).save(part, "PNG");
    if (!made) { QFile::remove(part); return {}; }
    if (!QFile::rename(part, file)) QFile::remove(part);          // another one was faster
    return readImage(file, want);
}

void Thumbs::clean() {
    pool()->start([] {
        const QDateTime old = QDateTime::currentDateTime().addDays(-60);
        for (const QFileInfo &f : QDir(folder()).entryInfoList(QDir::Files)) if (f.lastModified() < old) QFile::remove(f.filePath());
    });
}

class Response : public QQuickImageResponse {
public:
    QImage image;
    std::shared_ptr<std::atomic<bool>> dropped = std::make_shared<std::atomic<bool>>(false);
    void cancel() override { *dropped = true; }
    QQuickTextureFactory *textureFactory() const override { return QQuickTextureFactory::textureFactoryForImage(image); }
    QString errorString() const override { return image.isNull() ? QStringLiteral("no picture") : QString(); }
};

QQuickImageResponse *Thumbs::requestImageResponse(const QString &id, const QSize &size) {
    static QThreadPool *own = [] { auto *p = new QThreadPool; p->setMaxThreadCount(6); return p; }();
    auto *r = new Response;
    const QString path = QString::fromUtf8(QByteArray::fromPercentEncoding(id.section('?', 0, 0).toUtf8()));
    own->start([r, dropped = r->dropped, path, want = size.isValid() ? size : QSize(kSide, kSide)] {
        if (!*dropped) r->image = make(path, want);
        emit r->finished();          // always: the engine frees it only after this
    }, 0);
    return r;
}

}  // namespace files
