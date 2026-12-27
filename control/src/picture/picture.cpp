#include "picture.h"

#include <QColorSpace>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QImageWriter>
#include <QPainter>
#include <QSaveFile>
#include <QSet>

#ifdef BARCH_PICTURES
#include <jxl/decode_cxx.h>
#include <jxl/resizable_parallel_runner_cxx.h>
#include <memory>
#include <libheif/heif.h>
#include <libraw/libraw.h>
#endif

namespace picture {

static QString ending(const QString &name) { return name.section('.', -1).toLower(); }
static const QSet<QString> kRaw{"cr2", "cr3", "nef", "arw", "dng", "orf", "rw2", "raf", "pef", "srw"};
static const QSet<QString> kPlain{"png", "jpg", "jpeg", "jpe", "jfif", "gif", "webp", "bmp", "svg", "svgz", "ico", "tif", "tiff", "tga", "ppm", "pgm", "pbm", "xpm", "icns"};

bool shown(const QString &name) {
    const QString e = ending(name);
    if (!name.contains('.')) return false;
#ifdef BARCH_PICTURES
    if (e == "heic" || e == "heif" || e == "avif" || e == "jxl" || kRaw.contains(e)) return true;
#endif
    return kPlain.contains(e);
}

static QImage smaller(const QImage &i, int most) { return most > 0 && std::max(i.width(), i.height()) > most ? i.scaled(most, most, Qt::KeepAspectRatio, Qt::SmoothTransformation) : i; }
static QImage plain(QImage i) {
    if (i.colorSpace().isValid() && i.colorSpace() != QColorSpace(QColorSpace::SRgb)) i.convertToColorSpace(QColorSpace(QColorSpace::SRgb));
    return i;
}

#ifdef BARCH_PICTURES
static QImage heif(const QByteArray &data, QString *error) {
    heif_context *c = heif_context_alloc();
    heif_image_handle *h = nullptr;
    heif_image *im = nullptr;
    QImage out;
    heif_error e = heif_context_read_from_memory_without_copy(c, data.constData(), size_t(data.size()), nullptr);
    if (e.code == heif_error_Ok) e = heif_context_get_primary_image_handle(c, &h);
    if (e.code == heif_error_Ok) e = heif_decode_image(h, &im, heif_colorspace_RGB, heif_chroma_interleaved_RGBA, nullptr);          // it turns it by itself
    if (e.code == heif_error_Ok) {
        size_t stride = 0;
        const uint8_t *p = heif_image_get_plane_readonly2(im, heif_channel_interleaved, &stride);
        const int w = heif_image_get_width(im, heif_channel_interleaved), height = heif_image_get_height(im, heif_channel_interleaved);
        if (p) out = QImage(p, w, height, qsizetype(stride), QImage::Format_RGBA8888).copy();
        if (const size_t n = heif_image_handle_get_raw_color_profile_size(h); n > 0 && !out.isNull()) {
            QByteArray icc(qsizetype(n), 0);
            if (heif_image_handle_get_raw_color_profile(h, icc.data()).code == heif_error_Ok) out.setColorSpace(QColorSpace::fromIccProfile(icc));
        }
    }
    if (out.isNull() && error) *error = e.message;
    if (im) heif_image_release(im);
    if (h) heif_image_handle_release(h);
    heif_context_free(c);
    return out;
}

static QImage jxl(const QByteArray &data, QString *error) {
    auto runner = JxlResizableParallelRunnerMake(nullptr);
    auto d = JxlDecoderMake(nullptr);
    QImage out;
    QByteArray icc;
    const JxlPixelFormat format{4, JXL_TYPE_UINT8, JXL_NATIVE_ENDIAN, 0};
    JxlDecoderSubscribeEvents(d.get(), JXL_DEC_BASIC_INFO | JXL_DEC_COLOR_ENCODING | JXL_DEC_FULL_IMAGE);
    JxlDecoderSetParallelRunner(d.get(), JxlResizableParallelRunner, runner.get());
    JxlDecoderSetInput(d.get(), reinterpret_cast<const uint8_t *>(data.constData()), size_t(data.size()));
    JxlDecoderCloseInput(d.get());
    for (;;) {
        const JxlDecoderStatus s = JxlDecoderProcessInput(d.get());
        if (s == JXL_DEC_BASIC_INFO) {
            JxlBasicInfo info;
            if (JxlDecoderGetBasicInfo(d.get(), &info) != JXL_DEC_SUCCESS || quint64(info.xsize) * info.ysize > 400'000'000) break;
            JxlResizableParallelRunnerSetThreads(runner.get(), JxlResizableParallelRunnerSuggestThreads(info.xsize, info.ysize));
            out = QImage(int(info.xsize), int(info.ysize), QImage::Format_RGBA8888);
        } else if (s == JXL_DEC_COLOR_ENCODING) {
            size_t n = 0;
            if (JxlDecoderGetICCProfileSize(d.get(), JXL_COLOR_PROFILE_TARGET_DATA, &n) == JXL_DEC_SUCCESS && n > 0) {
                icc.resize(qsizetype(n));
                if (JxlDecoderGetColorAsICCProfile(d.get(), JXL_COLOR_PROFILE_TARGET_DATA, reinterpret_cast<uint8_t *>(icc.data()), n) != JXL_DEC_SUCCESS) icc.clear();
            }
        } else if (s == JXL_DEC_NEED_IMAGE_OUT_BUFFER) {
            if (out.isNull() || JxlDecoderSetImageOutBuffer(d.get(), &format, out.bits(), size_t(out.sizeInBytes())) != JXL_DEC_SUCCESS) { out = {}; break; }
        } else if (s == JXL_DEC_FULL_IMAGE || s == JXL_DEC_SUCCESS) {          // the first frame is enough
            if (!icc.isEmpty()) out.setColorSpace(QColorSpace::fromIccProfile(icc));
            return out;
        } else break;
    }
    if (error) *error = "The file is damaged";
    return {};
}

static QImage raw(const QString &path, int most, QString *error) {
    auto lib = std::make_unique<LibRaw>();
    int e = lib->open_file(QFile::encodeName(path).constData());
    if (e == LIBRAW_SUCCESS && lib->unpack_thumb() == LIBRAW_SUCCESS && lib->imgdata.thumbnail.tformat == LIBRAW_THUMBNAIL_JPEG) {
        const auto &t = lib->imgdata.thumbnail;
        const int full = std::max(lib->imgdata.sizes.width, lib->imgdata.sizes.height);
        if (std::max(t.twidth, t.theight) >= (most > 0 ? std::min(most, full / 2) : full * 9 / 10)) {
            QImage i = QImage::fromData(reinterpret_cast<const uchar *>(t.thumb), int(t.tlength), "JPG");
            const int flip = lib->imgdata.sizes.flip;
            if (flip == 3 || flip == 5 || flip == 6) i = i.transformed(QTransform().rotate(flip == 3 ? 180 : flip == 5 ? 270 : 90));
            if (!i.isNull()) return i;
        }
    }
    lib->imgdata.params.use_camera_wb = 1;
    lib->imgdata.params.output_bps = 8;
    if (e == LIBRAW_SUCCESS) e = lib->unpack();
    if (e == LIBRAW_SUCCESS) e = lib->dcraw_process();
    if (e == LIBRAW_SUCCESS)
        if (libraw_processed_image_t *p = lib->dcraw_make_mem_image(&e)) {
            const QImage i = p->type == LIBRAW_IMAGE_BITMAP && p->colors == 3 ? QImage(p->data, p->width, p->height, p->width * 3, QImage::Format_RGB888).copy() : QImage();
            LibRaw::dcraw_clear_mem(p);
            if (!i.isNull()) return i;
        }
    if (error) *error = LibRaw::strerror(e);
    return {};
}
#endif

QImage load(const QString &path, QString *error, int most) {
    const QString e = ending(path);
#ifdef BARCH_PICTURES
    if (kRaw.contains(e)) return smaller(raw(path, most, error), most);
    if (e == "heic" || e == "heif" || e == "avif" || e == "jxl") {
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly)) { if (error) *error = f.errorString(); return {}; }
        const QByteArray data = f.readAll();
        return smaller(plain(e == "jxl" ? jxl(data, error) : heif(data, error)), most);
    }
#endif
    QImageReader r(path);
    r.setDecideFormatFromContent(true);          // a .png that is a JPEG is a common thing
    r.setAutoTransform(true);
    r.setAllocationLimit(2048);
    QSize s = r.size();
    if (r.supportsOption(QImageIOHandler::ScaledSize) && s.isValid()) {
        if (e.startsWith("svg")) r.setScaledSize(s.scaled(most > 0 ? most : 2400, most > 0 ? most : 2400, Qt::KeepAspectRatio));          // no size of its own
        else if (most > 0 && std::max(s.width(), s.height()) > most * 2) r.setScaledSize(s.scaled(most * 2, most * 2, Qt::KeepAspectRatio));
    }
    QImage i = r.read();
    if (i.isNull()) { if (error) *error = r.errorString(); return {}; }
    return smaller(plain(i), most);
}

bool save(const QImage &image, const QString &path, QString *error) {
    QSaveFile f(path);          // the old one stays until the new one is whole
    if (!f.open(QIODevice::WriteOnly)) { if (error) *error = f.errorString(); return false; }
    QImageWriter w(&f, ending(path).toLatin1());
    const QString e = ending(path);
    if (e == "jpg" || e == "jpeg" || e == "webp") w.setQuality(93);
    QImage flat = image;
    if ((e == "jpg" || e == "jpeg") && image.hasAlphaChannel()) {          // it has none: on white, as paper
        flat = QImage(image.size(), QImage::Format_RGB32);
        flat.fill(Qt::white);
        QPainter(&flat).drawImage(0, 0, image);
    }
    if (!w.write(flat)) { if (error) *error = w.errorString(); f.cancelWriting(); return false; }
    if (!f.commit()) { if (error) *error = f.errorString(); return false; }
    return true;
}

}  // namespace picture
