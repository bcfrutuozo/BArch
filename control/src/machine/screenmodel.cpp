#include "screenmodel.h"

#include "dashboard.h"
#include "dashboardsettings.h"

#include <QBuffer>
#include <QColor>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QImage>
#include <QJsonArray>
#include <QPainter>
#include <QStandardPaths>
#include <QUrl>

#include <algorithm>
#include <tuple>

namespace {

struct ItemInfo {
    int id;
    const char *label, *group, *title, *unit, *sample;
};

// what each item is called here, and in MSI's pictures: its title, its unit, a value to draw it with
constexpr ItemInfo kItemInfo[] = {
    {dashboard::CpuTemp, "CPU temperature", "Temperatures", "cpu_core_temp", "c", "52"},
    {dashboard::SystemTemp, "System", "Temperatures", "system_temp", "c", "38"},
    {dashboard::MosTemp, "MOS", "Temperatures", "mos_temp", "c", "47"},
    {dashboard::ChipsetA, "Chipset A", "Temperatures", "chipseta_temp", "c", "55"},
    {dashboard::ChipsetB, "Chipset B", "Temperatures", "chipsetb_temp", "c", "51"},
    {dashboard::TSensor1, "T sensor 1", "Temperatures", "t_sen_1_temp", "c", "30"},
    {dashboard::TSensor2, "T sensor 2", "Temperatures", "t_sen_2_temp", "c", "31"},
    {dashboard::CpuFan, "CPU fan", "Fans", "cpu_fan", "rpm", "1120"},
    {dashboard::Pump1, "Pump / system fan 1", "Fans", "pump_sys_fan1", "rpm", "2400"},
    {dashboard::Pump2, "Pump / system fan 2", "Fans", "pump_sys_fan2", "rpm", "2380"},
    {dashboard::SysFan1, "System fan 1", "Fans", "system_fan1", "rpm", "980"},
    {dashboard::SysFan2, "System fan 2", "Fans", "system_fan2", "rpm", "975"},
    {dashboard::SysFan3, "System fan 3", "Fans", "system_fan3", "rpm", "990"},
    {dashboard::SysFan4, "System fan 4", "Fans", "system_fan4", "rpm", "960"},
    {dashboard::SysFan5, "System fan 5", "Fans", "system_fan5", "rpm", "970"},
    {dashboard::SysFan6, "System fan 6", "Fans", "system_fan6", "rpm", "985"},
    {dashboard::SysFan7, "System fan 7", "Fans", "system_fan7", "rpm", "965"},
    {dashboard::EzConnFan, "EZ Conn fan", "Fans", "ez_conn_fan", "rpm", "1460"},
    {dashboard::WaterFlow, "Water flow", "Other", "w_flow", "lm", "0"},
    {dashboard::CpuVoltage, "CPU voltage", "Other", "cpu_voltage", "v", "1.25"},
    {dashboard::DdrVoltage, "DDR voltage", "Other", "ddr_voltage", "v", "1.40"},
    {dashboard::CpuUsage, "CPU usage", "From this PC", "cpu_usage", "percent", "12"},
    {dashboard::GpuUsage, "GPU usage", "From this PC", "gpu_usage", "percent", "34"},
    {dashboard::RamUsage, "RAM usage", "From this PC", "ram_usage", "percent", "41"},
};

const ItemInfo *info(int id) {
    for (const auto &i : kItemInfo)
        if (i.id == id) return &i;
    return nullptr;
}

QString previewDir() { return QDir::homePath() + QStringLiteral("/.local/share/barch/dashboard-previews"); }
QString videoDir() { return QDir::homePath() + QStringLiteral("/.local/share/barch/dashboard"); }

QVariantMap defaults() {
    return {{"mode", "monitor"}, {"brightness", 100}, {"style", 1},
            {"items", QVariantList{dashboard::CpuTemp, dashboard::SystemTemp, dashboard::CpuFan, dashboard::CpuUsage, dashboard::GpuUsage, dashboard::RamUsage}},
            {"clock", 0}, {"hours24", true}, {"animation", 0}, {"upload", ""}, {"uploadHash", ""}};
}

QVariantList itemList(const QVariantMap &m) {
    QVariantList out;
    for (const QVariant &v : m["items"].toList())
        if (info(v.toInt())) out << v.toInt();
    return out;
}

// a picture of MSI's whose name ends so (their names are not consistent: "monito_", "font3" in font2...)
QString find(const QString &dir, const QString &ending) {
    static QHash<QString, QStringList> listed;
    auto it = listed.find(dir);
    if (it == listed.end()) it = listed.insert(dir, QDir(dir).entryList({"*.png"}, QDir::Files));
    for (const QString &f : *it)
        if (f.endsWith(ending)) return dir + '/' + f;
    return {};
}

// the style's color, from its sample digits
QColor tint(int style) {
    static QHash<int, QColor> known;
    if (known.contains(style)) return known[style];
    const QImage img(previewDir() + QStringLiteral("/HW Monitor/style%1/hw_monitor_%1_item1.png").arg(style));
    double r = 0, g = 0, b = 0;
    int n = 0;
    for (int y = 0; y < img.height(); y += 2)
        for (int x = 0; x < img.width(); x += 2) {
            const QColor c = img.pixelColor(x, y);
            if (c.alpha() < 200 || c.hsvSaturation() < 120 || c.value() < 160) continue;
            r += c.red(), g += c.green(), b += c.blue(), ++n;
        }
    return known[style] = n ? QColor(int(r / n), int(g / n), int(b / n)) : QColor(255, 176, 32);
}

// MSI's glyphs are stencils: a dark box with the letters cut out of it (MSI Center paints behind); the cut-out in the style's color
void glyph(QPainter &p, const QString &file, QPointF at, const QColor &color) {
    QImage src(file);
    if (src.isNull()) return;
    src = src.convertToFormat(QImage::Format_ARGB32);
    QImage out(src.size(), QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < src.height(); ++y) {
        const auto *in = reinterpret_cast<const QRgb *>(src.constScanLine(y));
        auto *o = reinterpret_cast<QRgb *>(out.scanLine(y));
        for (int x = 0; x < src.width(); ++x) {
            const int a = 255 - qAlpha(in[x]);
            o[x] = qPremultiply(qRgba(color.red(), color.green(), color.blue(), a));
        }
    }
    p.drawImage(at, out);
}

}  // namespace

ScreenModel::ScreenModel(QObject *parent) : QObject(parent) {
    connect(&m_ffmpeg, &QProcess::finished, this, [this](int code) { converted(code); });
    connect(&m_ffmpeg, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) converted(-1);
    });
    load();
}

void ScreenModel::load() {
    m_shown = defaults();
    const QVariantMap file = dashboardsettings::read().toVariantMap();
    for (auto it = file.begin(); it != file.end(); ++it)
        if (m_shown.contains(it.key())) m_shown[it.key()] = it.value();
    m_draft = m_shown;
    draw();
    emit changed();
}

bool ScreenModel::pending() const { return m_draft != m_shown; }

QVariantList ScreenModel::items() const {
    QVariantList out;
    for (const auto &i : kItemInfo) out << QVariantMap{{"id", i.id}, {"label", i.label}, {"group", i.group}};
    return out;
}

QString ScreenModel::previews() const {
    return QFileInfo::exists(previewDir() + "/HW Monitor") ? QUrl::fromLocalFile(previewDir()).toString() : QString();
}

QVariantList ScreenModel::clocks() const {
    QVariantList out;
    for (int i = 1; i <= 10; ++i) out << QUrl::fromLocalFile(previewDir() + QStringLiteral("/Clock/system_clock_%1.gif").arg(i)).toString();
    return out;
}

// the screen's own, in the order its slots were read (0..5)
QVariantList ScreenModel::animations() const {
    QVariantList out;
    for (const char *name : {"Image_1", "Image_2", "gif_1", "gif_2", "video_1", "video_2"}) {
        const QString base = previewDir() + "/Gif/Image/" + name;
        out << QUrl::fromLocalFile(QFileInfo::exists(base + ".gif") ? base + ".gif" : base + ".png").toString();
    }
    return out;
}

int ScreenModel::pages() const { return std::max<int>(1, (int(itemList(m_draft).size()) + 5) / 6); }

void ScreenModel::setPage(int page) {
    page = std::clamp(page, 0, pages() - 1);
    if (page == m_page) return;
    m_page = page;
    draw();
}

bool ScreenModel::ffmpeg() const { return !QStandardPaths::findExecutable("ffmpeg").isEmpty(); }

QString ScreenModel::video() const {
    const QString mp4 = m_draft["upload"].toString();
    if (mp4.isEmpty()) return {};
    const QString thumb = mp4.left(mp4.size() - 4) + ".png";
    return QFileInfo::exists(thumb) ? QUrl::fromLocalFile(thumb).toString() : QString();
}

void ScreenModel::set(const QString &key, const QVariant &value) {
    if (!m_draft.contains(key) || key == "upload" || key == "uploadHash" || key == "items") return;
    QVariant v = value;
    if (key == "brightness") v = std::clamp(value.toInt(), 0, 100);
    else if (key == "style") v = std::clamp(value.toInt(), 1, 3);
    else if (key == "clock") v = std::clamp(value.toInt(), 0, 9);
    else if (key == "animation") v = std::clamp(value.toInt(), 0, 5);
    else if (key == "hours24") v = value.toBool();
    else if (key == "mode") {
        static const QStringList modes{"monitor", "clock", "animation", "media", "off"};
        if (!modes.contains(value.toString()) || (value.toString() == "media" && m_draft["upload"].toString().isEmpty())) return;
        v = value.toString();
    }
    if (m_draft[key] == v) return;
    m_draft[key] = v;
    if (key == "style" || key == "brightness") draw();
    emit changed();
}

void ScreenModel::toggleItem(int id) {
    if (!info(id)) return;
    QVariantList list = itemList(m_draft);
    if (list.contains(id)) {
        if (list.size() == 1) return;          // a page shows one at least
        list.removeAll(id);
    } else if (list.size() < int(dashboard::kPerPage * dashboard::kPages)) list << id;
    else return;
    m_draft["items"] = list;
    m_page = std::min(m_page, pages() - 1);
    draw();
    emit changed();
}

void ScreenModel::moveItem(int id, int by) {
    QVariantList list = itemList(m_draft);
    const int i = int(list.indexOf(id)), j = i + by;
    if (i < 0 || j < 0 || j >= list.size()) return;
    list.move(i, j);
    m_draft["items"] = list;
    draw();
    emit changed();
}

// a page of the monitoring as the screen draws it (checked against a photo of it, 2026-12-12): the firmware's own header
// (CPU core and chipset A, in white; nothing chooses it), then the six places in one column, the title in white on the
// left, the value in the style's color on the right, a thin line between them
void ScreenModel::draw() {
    const int style = std::clamp(m_draft["style"].toInt(), 1, 3);
    const QImage bg(previewDir() + QStringLiteral("/HW Monitor/BG/hw_monitor_%1_mutil.png").arg(style));
    if (bg.isNull()) {
        m_picture.clear();
        emit pictureChanged();
        return;
    }
    QImage img(dashboard::kWidth, dashboard::kHeight, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::black);
    QPainter p(&img);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.setRenderHint(QPainter::Antialiasing);
    p.drawImage(img.rect(), bg);
    p.fillRect(QRect(0, 0, dashboard::kWidth, 104), Qt::black);
    const QString font = previewDir() + QStringLiteral("/MultiHWMonitor/font%1").arg(style - 1);
    const QColor color = tint(style);
    const auto number = [&](const QString &value, qreal right, qreal y, const QColor &c) {
        qreal at = right;
        for (const QChar ch : value) at -= ch == '.' ? 14 : 34;
        for (const QChar ch : value) {
            if (ch == '.') {
                glyph(p, find(font, "num_point.png"), {at - 10, y}, c);
                at += 14;
            } else {
                glyph(p, find(font, QStringLiteral("num_%1.png").arg(ch)), {at, y}, c);
                at += 34;
            }
        }
    };
    // the header
    QFont small(QStringLiteral("Segoe UI"), 9);
    p.setFont(small);
    p.setPen(QColor(200, 200, 200));
    for (const auto &[label, value, x] : {std::tuple{"CPU CORE", "46", 62}, std::tuple{"ChipA", "51", 222}}) {
        p.save();
        p.translate(x, 92);
        p.rotate(-90);
        p.drawText(QRectF(0, 0, 60, 30), Qt::AlignLeft | Qt::TextWordWrap, QString::fromLatin1(label));
        p.restore();
        number(QString::fromLatin1(value), x + 30 + 68, 30, Qt::white);
    }
    const QVariantList list = itemList(m_draft);
    const int first = m_page * 6;
    for (int k = 0; k < 6 && first + k < list.size(); ++k) {
        const ItemInfo *i = info(list[first + k].toInt());
        const qreal y = 160 + k * 91;
        glyph(p, find(font, QStringLiteral("title_%1.png").arg(i->title)), {44, y}, Qt::white);
        number(QString::fromLatin1(i->sample), 300, y + 6, color);
        const QString unit = find(font, QStringLiteral("unit_%1.png").arg(i->unit));
        if (!unit.isEmpty()) glyph(p, unit, {306, y + 44}, Qt::white);
        if (k < 5 && first + k + 1 < list.size()) p.fillRect(QRectF(50, y + 84, 300, 2), QColor(color.red(), color.green(), color.blue(), 150));
    }
    // what the brightness does, a little softened: a dim screen still reads
    p.fillRect(img.rect(), QColor(0, 0, 0, int((100 - m_draft["brightness"].toInt()) * 2)));
    p.end();
    QByteArray jpg;
    QBuffer buf(&jpg);
    buf.open(QIODevice::WriteOnly);
    img.convertToFormat(QImage::Format_RGB32).save(&buf, "JPG", 90);
    m_picture = QStringLiteral("data:image/jpeg;base64,") + QString::fromLatin1(jpg.toBase64());
    emit pictureChanged();
}

// his video or image, as the screen plays it: cut to fill 400x864, 30 fps, at most a minute (5.3 MB at that rate);
// an image becomes ten seconds of itself. Its first frame next to it, for the preview.
void ScreenModel::prepare(const QString &fileUrl) {
    if (m_ffmpeg.state() != QProcess::NotRunning) return;
    const QString in = QUrl(fileUrl).isLocalFile() ? QUrl(fileUrl).toLocalFile() : fileUrl;
    m_error.clear();
    if (!QFileInfo::exists(in)) {
        m_error = "file not found";
        emit convertingChanged();
        return;
    }
    QDir().mkpath(videoDir());
    const QString fit = QStringLiteral("scale=%1:%2:force_original_aspect_ratio=increase,crop=%1:%2,fps=30,format=yuv420p")
                            .arg(dashboard::kWidth).arg(dashboard::kHeight);
    static const QStringList stills{"png", "jpg", "jpeg", "bmp", "webp"};
    QStringList args{"-y", "-hide_banner", "-loglevel", "error"};
    if (stills.contains(QFileInfo(in).suffix().toLower())) args << "-loop" << "1" << "-t" << "10";
    args << "-i" << in << "-t" << "60" << "-an" << "-vf" << fit << "-c:v" << "libx264" << "-profile:v" << "baseline" << "-level" << "3.1"
         << "-preset" << "slow" << "-b:v" << "600k" << "-maxrate" << "700k" << "-bufsize" << "1400k" << "-movflags" << "+faststart"
         << videoDir() + "/next.mp4" << "-vf" << fit << "-frames:v" << "1" << videoDir() + "/next.png";
    m_converting = QFileInfo(in).fileName();
    emit convertingChanged();
    m_ffmpeg.start(QStandardPaths::findExecutable("ffmpeg"), args);
}

void ScreenModel::converted(int code) {
    const QString mp4 = videoDir() + "/next.mp4";
    QFile f(mp4);
    if (code != 0 || !f.open(QIODevice::ReadOnly)) {
        m_error = code == -1 ? "ffmpeg did not start" : QString::fromLocal8Bit(m_ffmpeg.readAllStandardError()).trimmed().section('\n', -1);
        if (m_error.isEmpty()) m_error = "ffmpeg failed";
    } else if (f.size() > qint64(dashboard::kMaxFile)) {
        m_error = QStringLiteral("the video came out at %1 MB, over what the screen takes").arg(f.size() / 1048576.0, 0, 'f', 1);
    } else {
        const QString hash = QString::fromLatin1(QCryptographicHash::hash(f.readAll(), QCryptographicHash::Sha256).toHex());
        f.close();
        const QString base = videoDir() + '/' + hash.left(16);
        QFile::remove(base + ".mp4");
        QFile::remove(base + ".png");
        QFile::rename(mp4, base + ".mp4");
        QFile::rename(videoDir() + "/next.png", base + ".png");
        m_draft["upload"] = base + ".mp4";
        m_draft["uploadHash"] = hash;
        m_draft["mode"] = "media";
        emit changed();
    }
    m_converting.clear();
    emit convertingChanged();
}

void ScreenModel::send() {
    if (!pending()) return;
    if (!dashboardsettings::merge(QJsonObject::fromVariantMap(m_draft))) {
        m_error = "could not write dashboard.json";
        emit convertingChanged();
        return;
    }
    m_shown = m_draft;
    // only what the screen has or may have again stays
    for (const QFileInfo &fi : QDir(videoDir()).entryInfoList({"*.mp4", "*.png"}, QDir::Files)) {
        const QString base = fi.absolutePath() + '/' + fi.completeBaseName();
        if (base + ".mp4" != QFileInfo(m_draft["upload"].toString()).absoluteFilePath() && fi.completeBaseName() != "next") QFile::remove(fi.absoluteFilePath());
    }
    emit changed();
}

void ScreenModel::discard() {
    m_draft = m_shown;
    m_page = 0;
    draw();
    emit changed();
}
