#include "gallery.h"
#include "background.h"
#include "pdf.h"
#include "picture.h"
#include "sys.h"

#include <QCache>
#include <QClipboard>
#include <QCollator>
#include <QDir>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QGuiApplication>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMutex>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTransform>
#include <QUrl>

namespace view {

// ---- the pictures, off the window's thread, the last ones kept for going back and forth
static QMutex s_lock;
static QCache<QString, QImage> &kept() { static QCache<QString, QImage> c(700); return c; }          // in megabytes
static QString stampOf(const QString &path) { const QFileInfo f(path); return QString::number(f.lastModified().toMSecsSinceEpoch()) + '-' + QString::number(f.size()); }
static QImage get(const QString &path, QString *error = nullptr) {
    const QString key = path + '|' + stampOf(path);
    { const QMutexLocker held(&s_lock); if (const QImage *i = kept().object(key)) return *i; }
    const QImage i = picture::load(path, error);
    if (!i.isNull()) { const QMutexLocker held(&s_lock); kept().insert(key, new QImage(i), std::max(1, int(i.sizeInBytes() >> 20))); }
    return i;
}

class Drawn : public QQuickImageResponse {
public:
    Drawn() : gone(std::make_shared<std::atomic<bool>>(false)) {}
    QQuickTextureFactory *textureFactory() const override { return QQuickTextureFactory::textureFactoryForImage(image); }
    QString errorString() const override { return error; }
    void cancel() override { *gone = true; }
    void draw(std::function<QImage(QString *)> f, QThreadPool *pool) {
        pool->start([this, f = std::move(f)] { if (!*gone) { image = f(&error); if (image.isNull() && error.isEmpty()) error = "nothing to show"; } emit finished(); });
    }
    std::shared_ptr<std::atomic<bool>> gone;
    QImage image;
    QString error;
};

QQuickImageResponse *Pictures::requestImageResponse(const QString &id, const QSize &) {
    const QString path = QUrl::fromPercentEncoding(id.section('?', 0, 0).toUtf8());
    auto *r = new Drawn;
    r->draw([path](QString *error) {
        QImage i = get(path, error);
        if (std::max(i.width(), i.height()) > 16384) i = i.scaled(16384, 16384, Qt::KeepAspectRatio, Qt::SmoothTransformation);          // the most a texture may be
        return i;
    }, files::pool());
    return r;
}
QQuickImageResponse *Pages::requestImageResponse(const QString &id, const QSize &size) {
    const QStringList p = id.split('/');
    // two at a time: poppler waits for itself, and what scrolled by is dropped in the queue
    static QThreadPool *pool = [] { auto *t = new QThreadPool; t->setMaxThreadCount(2); return t; }();
    auto *r = new Drawn;
    r->draw([book = Book::of(p.value(0).toInt()), page = p.value(1).toInt(), night = p.value(2) == "1", turn = p.value(3).toInt() & 3, width = size.width() > 0 ? size.width() : 800](QString *) { return book ? book->draw(page, width, night, turn) : QImage(); }, pool);
    return r;
}

QImage changed(const QImage &image, int turn, bool flip, const QRectF &crop, int most) {
    QImage i = flip ? image.flipped(Qt::Horizontal) : image;
    if (turn % 4) i = i.transformed(QTransform().rotate(90 * (turn % 4)));
    if (crop.isValid() && crop != QRectF(0, 0, 1, 1)) {
        const QRect r(qRound(crop.x() * i.width()), qRound(crop.y() * i.height()), qRound(crop.width() * i.width()), qRound(crop.height() * i.height()));
        i = i.copy(r.intersected(i.rect()));
    }
    if (most > 0 && std::max(i.width(), i.height()) > most) i = i.scaled(most, most, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    return i;
}

// ---- the file and its neighbors
Gallery::Gallery(QObject *parent) : QObject(parent), m_gone(std::make_shared<std::atomic<bool>>(false)), m_watch(new QFileSystemWatcher(this)) {
    m_later.setSingleShot(true);
    m_later.setInterval(250);
    connect(&m_later, &QTimer::timeout, this, &Gallery::look);
    connect(m_watch, &QFileSystemWatcher::directoryChanged, this, [this] { m_later.start(); });
    connect(m_watch, &QFileSystemWatcher::fileChanged, this, [this] { m_later.start(); });
}
Gallery::~Gallery() { *m_gone = true; }

bool Gallery::opens(const QString &name) { return picture::shown(name) || name.endsWith(".pdf", Qt::CaseInsensitive); }

void Gallery::setPath(const QString &path) {
    if (path == m_path) return;
    if (!m_watch->files().isEmpty()) m_watch->removePaths(m_watch->files());
    m_path = path;
    m_facts.clear();
    if (path.isEmpty()) m_kind.clear();
    else if (path.endsWith(".pdf", Qt::CaseInsensitive)) m_kind = "pdf";
    else {
        const QString e = path.section('.', -1).toLower();
        m_kind = (e == "gif" || e == "webp") && QImageReader(path).imageCount() > 1 ? "moving" : "picture";
    }
    m_stamp = stampOf(path);
    if (!path.isEmpty()) m_watch->addPath(path);
    emit changed();
    emit factsChanged();
    look();
}

void Gallery::look() {
    if (m_path.isEmpty()) return;
    const QString dir = QFileInfo(m_path).path();
    if (!m_watch->directories().contains(dir)) { if (!m_watch->directories().isEmpty()) m_watch->removePaths(m_watch->directories()); m_watch->addPath(dir); }
    files::pool()->start([this, gone = m_gone, dir, path = m_path] {
        QStringList names;
        const bool pdf = path.endsWith(".pdf", Qt::CaseInsensitive);          // next to a picture come pictures, next to a PDF the PDFs
        for (const QString &n : QDir(dir).entryList(QDir::Files)) if (opens(n) && n.endsWith(".pdf", Qt::CaseInsensitive) == pdf) names << n;
        QCollator c;
        c.setNumericMode(true);
        c.setCaseSensitivity(Qt::CaseInsensitive);
        std::sort(names.begin(), names.end(), c);
        QStringList list;
        for (const QString &n : std::as_const(names)) list << (dir == "/" ? "/" : dir + '/') + n;
        if (!list.contains(path) && QFileInfo::exists(path)) list.prepend(path);          // an ending of its own
        const QString stamp = stampOf(path);
        QMetaObject::invokeMethod(qApp, [this, gone, path, list, stamp] {
            if (*gone || path != m_path) return;
            const int was = at();
            if (list != m_list) { m_list = list; emit listChanged(); }
            if (!list.contains(path)) { setPath(list.isEmpty() ? QString() : list[std::clamp(was, 0, int(list.size()) - 1)]); return; }          // it is gone
            if (stamp != m_stamp) { m_stamp = stamp; m_facts.clear(); emit factsChanged(); }
            if (!m_watch->files().contains(path)) m_watch->addPath(path);          // a program that saves by replacing
            emit changed();
            // the next and the one before, ready when they are asked for
            for (int by : {1, -1}) if (const QString n = m_list.value(at() + by); !n.isEmpty() && picture::shown(n)) files::pool()->start([n] { get(n); });
        }, Qt::QueuedConnection);
    });
}
void Gallery::step(int by) { if (m_list.size() > 1 && at() >= 0) setPath(m_list[(at() + by + m_list.size()) % m_list.size()]); }

void Gallery::readFacts() {
    if (m_path.isEmpty() || !m_facts.isEmpty()) return;
    kit::run(this, {"exiftool", "-j", "-d", "%Y-%m-%d %H:%M", "-c", "%.6f", "--", m_path}, [this, path = m_path](int, const QByteArray &out, const QByteArray &) {
        if (path != m_path) return;
        const QJsonObject o = QJsonDocument::fromJson(out).array().at(0).toObject();
        const auto s = [&](const char *k) { return o[QLatin1String(k)].toVariant().toString(); };
        QVariantList l;
        const auto add = [&](const char *k, const QString &v) { if (!v.trimmed().isEmpty()) l.append(QVariantMap{{"k", k}, {"v", v.trimmed()}}); };
        add("Size", kit::Sys::size(double(QFileInfo(path).size())));
        if (m_kind == "pdf") {
            add("Title", s("Title")); add("Author", s("Author")); add("Pages", s("PageCount")); add("Made with", s("Creator")); add("PDF", s("PDFVersion")); add("Created", s("CreateDate"));
        } else {
            const double w = o["ImageWidth"].toDouble(), h = o["ImageHeight"].toDouble();
            if (w > 0) add("Picture", QString("%1 × %2").arg(w).arg(h) + (w * h >= 1e6 ? "  (" + QString::number(w * h / 1e6, 'f', 1) + " MP)" : ""));
            add("Kind", s("FileType"));
            add("Taken", s("DateTimeOriginal"));
            add("Camera", s("Model").startsWith(s("Make")) ? s("Model") : s("Make") + ' ' + s("Model"));
            add("Lens", s("LensModel"));
            QStringList shot;
            if (o.contains("ExposureTime")) shot << s("ExposureTime") + " s";
            if (o.contains("FNumber")) shot << "f/" + s("FNumber");
            if (o.contains("ISO")) shot << "ISO " + s("ISO");
            if (o.contains("FocalLength")) shot << s("FocalLength");
            add("Shot", shot.join("  "));
            add("Colors", s("ProfileDescription"));
            add("Place", s("GPSPosition"));
            add("Program", s("Software"));
        }
        add("Modified", QFileInfo(path).lastModified().toString("yyyy-MM-dd HH:mm"));
        m_facts = l;
        emit factsChanged();
    }, 20);
}

void Gallery::throwAway() {
    if (m_path.isEmpty()) return;
    files::pool()->start([this, gone = m_gone, path = m_path] {
        const QString why = kit::toTrash({path});
        QMetaObject::invokeMethod(qApp, [this, gone, path, why] {
            if (*gone) return;
            emit told(why.isEmpty() ? "“" + QFileInfo(path).fileName() + "” to the trash" : why, !why.isEmpty());
            if (why.isEmpty()) look();
        }, Qt::QueuedConnection);
    });
}

void Gallery::save(int turn, bool flip, const QRectF &crop, int most, const QString &to) {
    files::pool()->start([this, gone = m_gone, path = m_path, turn, flip, crop, most, to] {
        QString error;
        QString out = to.isEmpty() ? path : to;
        // a kind it cannot write (a camera's raw file, HEIC) goes on as a JPEG beside it
        static const QStringList writes{"png", "jpg", "jpeg", "webp", "bmp", "tif", "tiff"};
        const bool swap = to.isEmpty() && writes.contains(path.section('.', -1).toLower());
        if (!writes.contains(out.section('.', -1).toLower())) out = out.left(out.lastIndexOf('.')) + ".jpg";
        const QString fresh = kit::freeName(out);
        const QImage i = view::changed(get(path, &error), turn, flip, crop, most);
        bool ok = !i.isNull() && picture::save(i, fresh, &error);
        if (ok && !QStandardPaths::findExecutable("exiftool").isEmpty()) {          // when and where it was taken goes along; how it was held no longer holds
            QProcess p;
            p.start("exiftool", {"-q", "-q", "-overwrite_original", "-TagsFromFile", path, "-all:all", "--Orientation", "--ThumbnailImage", "--PreviewImage", "--ColorSpaceTags", "--ICC_Profile", fresh});
            p.waitForFinished(15000);
        }
        if (ok && swap) {
            if (const QString why = kit::toTrash({path}); !why.isEmpty()) { ok = false; error = why; QFile::remove(fresh); }
            else ok = QFile::rename(fresh, path);
        }
        const QString now = swap ? path : fresh;
        QMetaObject::invokeMethod(qApp, [this, gone, ok, error, swap, now, path] {
            if (*gone) return;
            if (!ok) { emit told("It was not saved. " + error, true); return; }
            emit told(swap ? "Saved. The one before is in the trash" : "Saved as “" + QFileInfo(now).fileName() + "”", false);
            if (path == m_path && now != path) setPath(now); else look();
        }, Qt::QueuedConnection);
    });
}

void Gallery::copy(int turn, bool flip, const QRectF &crop) {
    files::pool()->start([this, gone = m_gone, path = m_path, turn, flip, crop] {
        const QImage i = view::changed(get(path), turn, flip, crop, 0);
        QMetaObject::invokeMethod(qApp, [this, gone, i] { if (*gone || i.isNull()) return; QGuiApplication::clipboard()->setImage(i); emit told("Picture copied", false); }, Qt::QueuedConnection);
    });
}

void Gallery::readText() {
    emit told("Reading…", false);
    files::pool()->start([this, gone = m_gone, path = m_path] {
        const QString text = kit::textIn(get(path));
        QMetaObject::invokeMethod(qApp, [this, gone, text] {
            if (*gone) return;
            if (text.isEmpty()) { emit told("No text was found in it", true); return; }
            QGuiApplication::clipboard()->setText(text);
            emit told("Text copied: " + text.simplified().left(70), false);
        }, Qt::QueuedConnection);
    });
}

}  // namespace view
