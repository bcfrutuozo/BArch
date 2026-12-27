#include "pdf.h"
#include "background.h"
#include "form.h"
#include "picture.h"
#include "sys.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QImage>
#include <QImageReader>
#include <QTemporaryDir>
#include <QXmlStreamReader>

#include <poppler-document.h>
#include <poppler-image.h>
#include <poppler-page-renderer.h>
#include <poppler-page.h>

namespace view {

using Flag = std::shared_ptr<std::atomic<bool>>;          // set: nobody waits for it any more
static QMutex s_lock;
static QHash<int, std::weak_ptr<Book>> s_books;
static int s_last = 0;

Book::~Book() = default;
std::shared_ptr<Book> Book::of(int id) { const QMutexLocker held(&s_lock); return s_books.value(id).lock(); }

std::shared_ptr<Book> Book::open(const QString &path, const QString &password, QString *error, bool *locked) {
    const std::string word = password.toStdString();
    std::unique_ptr<poppler::document> doc(poppler::document::load_from_file(QFile::encodeName(path).toStdString(), word, word));
    if (!doc) { *error = QFileInfo::exists(path) ? "This is not a PDF, or it is damaged" : "It is not there any more"; return {}; }
    if (doc->is_locked()) { *locked = true; return {}; }
    auto b = std::make_shared<Book>();
    for (int i = 0; i < doc->pages(); ++i) {
        const std::unique_ptr<poppler::page> p(doc->create_page(i));
        const poppler::rectf r = p ? p->page_rect(poppler::crop_box) : poppler::rectf(0, 0, 595, 842);
        const bool side = p && (p->orientation() == poppler::page::landscape || p->orientation() == poppler::page::seascape);
        b->sizes << (side ? QSizeF(r.height(), r.width()) : QSizeF(r.width(), r.height()));
    }
    b->doc = std::move(doc);
    return b;
}

QImage Book::draw(int n, int width, bool night, int turn) {
    const QMutexLocker held(&lock);
    const std::unique_ptr<poppler::page> p(n >= 0 && n < sizes.size() ? doc->create_page(n) : nullptr);
    if (!p) return {};
    const QSizeF s = sizes[n];
    const double across = turn % 2 ? s.height() : s.width(), down = turn % 2 ? s.width() : s.height();
    const double most = std::sqrt(60e6 / (across * down));          // 60 megapixels a page
    const double dpi = 72 * std::min(most, width / across);
    poppler::page_renderer r;
    r.set_render_hint(poppler::page_renderer::antialiasing);
    r.set_render_hint(poppler::page_renderer::text_antialiasing);
    r.set_image_format(poppler::image::format_argb32);
    const poppler::image i = r.render_page(p.get(), dpi, dpi, -1, -1, -1, -1, poppler::rotation_enum(turn));
    if (!i.is_valid()) return {};
    QImage out = QImage(reinterpret_cast<const uchar *>(i.const_data()), i.width(), i.height(), i.bytes_per_row(), QImage::Format_ARGB32).copy().convertToFormat(QImage::Format_RGB32);
    if (night) {          // the paper dark, the ink light, the colors' own hue kept
        for (int y = 0; y < out.height(); ++y) {
            auto *line = reinterpret_cast<QRgb *>(out.scanLine(y));
            for (int x = 0; x < out.width(); ++x) {
                const int r0 = qRed(line[x]), g0 = qGreen(line[x]), b0 = qBlue(line[x]);
                const int shift = 255 - std::max({r0, g0, b0}) - std::min({r0, g0, b0});
                const auto in = [](int v) { return 30 + v * 200 / 255; };          // not black on white the other way round: easier on the eyes
                line[x] = qRgb(in(r0 + shift), in(g0 + shift), in(b0 + shift));
            }
        }
    }
    return out;
}

QList<Word> Book::words(int n) {
    const QMutexLocker held(&lock);
    QList<Word> out;
    const std::unique_ptr<poppler::page> p(n >= 0 && n < sizes.size() ? doc->create_page(n) : nullptr);
    if (!p) return out;
    for (const poppler::text_box &t : p->text_list()) {
        const poppler::byte_array u = t.text().to_utf8();
        const poppler::rectf r = t.bbox();
        out.append({QString::fromUtf8(u.data(), qsizetype(u.size())), QRectF(r.left(), r.top(), r.width(), r.height()), t.has_space_after()});
    }
    return out;
}

static QString plain(const QString &s) {
    QString out;
    for (const QChar c : s.normalized(QString::NormalizationForm_KD)) if (c.category() != QChar::Mark_NonSpacing) out += c.toCaseFolded();
    return out;
}

QList<QRectF> find(const QList<Word> &words, const QString &text) {
    const QString want = plain(text.simplified());
    QList<QRectF> out;
    if (want.isEmpty()) return out;
    // the page as one line, knowing where each word began
    QString all;
    QList<QPair<qsizetype, qsizetype>> spans;
    for (const Word &w : words) {
        const QString t = plain(w.text);
        spans.append({all.size(), t.size()});
        all += t + ' ';
    }
    for (qsizetype at = all.indexOf(want); at >= 0; at = all.indexOf(want, at + 1)) {
        QRectF line;
        for (int i = 0; i < words.size(); ++i) {
            const auto [from, size] = spans[i];
            const qsizetype a = std::max(at, from), b = std::min(at + want.size(), from + size);
            if (a >= b) continue;
            const QRectF r = words[i].at;
            const QRectF part(r.left() + r.width() * double(a - from) / double(size), r.top(), r.width() * double(b - a) / double(size), r.height());
            if (!line.isNull() && (std::abs(line.center().y() - part.center().y()) > part.height() / 2 || part.left() < line.left())) { out << line; line = part; }          // on the next line
            else line = line.isNull() ? part : line.united(part);
        }
        if (!line.isNull()) out << line;
    }
    return out;
}

QList<int> pagesOf(const QString &text, int count) {
    QList<int> out;
    for (const QString &raw : text.split(',')) {
        const QString part = raw.simplified().remove(' ');
        if (part.isEmpty()) continue;
        const qsizetype dash = part.indexOf('-');
        bool a = true, b = true;
        int from = dash == 0 ? 1 : (dash > 0 ? part.left(dash) : part).toInt(&a), to = dash < 0 ? from : dash == part.size() - 1 ? count : part.mid(dash + 1).toInt(&b);
        if (!a || !b || from < 1 || to > count || from > to) return {};
        for (int i = from; i <= to; ++i) out << i - 1;
    }
    return out;
}

// ---- the window's side
static void deliver(const Flag &flag, std::function<void()> f) { QMetaObject::invokeMethod(qApp, [flag, f = std::move(f)] { if (!*flag) f(); }, Qt::QueuedConnection); }
static void quit(Flag &f) { if (f) *f = true; f.reset(); }
Pdf::~Pdf() { quit(m_loading); quit(m_searching); }

void Pdf::setPath(const QString &path) {
    if (path == m_path) return;
    m_path = path;
    m_book.reset();
    m_outline.clear();
    m_hits.clear();
    m_fields.clear();
    m_password.clear();
    quit(m_searching);
    m_state = "";
    emit pathChanged();
    emit outlineChanged();
    emit hitsChanged();
    emit fieldsChanged();
    load({});
}
void Pdf::unlock(const QString &password) { m_password = password; load(password); }


void Pdf::load(const QString &password) {
    quit(m_loading);
    if (m_path.isEmpty()) { emit changed(); return; }
    m_state = "loading";
    emit changed();
    const Flag flag = m_loading = std::make_shared<std::atomic<bool>>(false);
    files::pool()->start([this, flag, path = m_path, password] {
        QString error;
        bool locked = false;
        auto book = Book::open(path, password, &error, &locked);
        deliver(flag, [this, book, error, locked, password] {
            m_book = book;
            m_error = error;
            m_state = book ? "ready" : locked ? (password.isEmpty() ? "locked" : "wrong") : "error";
            if (book) { const QMutexLocker held(&s_lock); s_books.removeIf([](auto it) { return it.value().expired(); }); m_id = ++s_last; s_books[m_id] = book; }
            emit changed();
            if (book) readOutline();
            if (book) files::pool()->start([this, flag = m_loading, path = m_path, password] {
                QVariantList l;
                for (const Field &f : fieldsOf(path, password)) l.append(QVariantMap{{"page", f.page}, {"id", f.id}, {"kind", f.kind}, {"name", f.name}, {"x", f.at.x()}, {"y", f.at.y()}, {"w", f.at.width()}, {"h", f.at.height()}, {"value", f.value}, {"options", f.options}, {"many", f.many}, {"fixed", f.fixed}, {"size", f.size}});
                deliver(flag, [this, l] { m_fields = l; if (!l.isEmpty()) emit fieldsChanged(); });
            });
        });
    });
}

void Pdf::readOutline() {
    // poppler's C++ side does not say the page of an entry; its own pdftohtml does
    QStringList c{"pdftohtml", "-xml", "-i", "-stdout", "-f", "1", "-l", "1"};
    if (!m_password.isEmpty()) return;          // it would be on a command line
    kit::run(this, c << m_path, [this, id = m_id](int, const QByteArray &out, const QByteArray &) {
        if (id != m_id) return;
        const qsizetype from = out.indexOf("<outline>"), to = out.lastIndexOf("</outline>");
        if (from < 0 || to < from) return;
        QXmlStreamReader x(out.mid(from, to - from + 10));
        int depth = -1;
        QVariantList list;
        while (!x.atEnd()) {
            x.readNext();
            if (x.isStartElement() && x.name() == u"outline") ++depth;
            else if (x.isEndElement() && x.name() == u"outline") --depth;
            else if (x.isStartElement() && x.name() == u"item") {
                const int page = x.attributes().value("page").toInt() - 1;
                list.append(QVariantMap{{"title", x.readElementText(QXmlStreamReader::IncludeChildElements).simplified()}, {"page", page}, {"depth", std::max(0, depth)}});
            }
        }
        m_outline = list;
        emit outlineChanged();
    }, 30);
}

void Pdf::search(const QString &text) {
    quit(m_searching);
    m_hits.clear();
    if (!m_book || text.simplified().size() < 2) { emit hitsChanged(); return; }
    const Flag flag = m_searching = std::make_shared<std::atomic<bool>>(false);
    emit hitsChanged();
    files::pool()->start([this, flag, text, book = m_book] {
        QVariantList batch;
        const int count = int(book->sizes.size());
        int total = 0;
        for (int p = 0; p < count && !*flag; ++p) {
            for (const QRectF &r : find(book->words(p), text)) { batch.append(QVariantMap{{"page", p}, {"x", r.x()}, {"y", r.y()}, {"w", r.width()}, {"h", r.height()}}); ++total; }
            const bool last = p == count - 1 || total > 5000;
            if (last || (!batch.isEmpty() && p % 20 == 0)) deliver(flag, [this, last, some = std::exchange(batch, {})] { m_hits += some; if (last) m_searching.reset(); emit hitsChanged(); });
            if (last) break;
        }
    });
}

void Pdf::words(int page) {
    if (!m_book) return;
    files::pool()->start([this, flag = m_loading, page, book = m_book] {
        QVariantList l;
        for (const Word &w : book->words(page)) l.append(QVariantMap{{"t", w.text}, {"x", w.at.x()}, {"y", w.at.y()}, {"w", w.at.width()}, {"h", w.at.height()}, {"s", w.space}});
        deliver(flag, [this, page, l] { emit wordsReady(page, l); });
    });
}

// ---- new files out of it, by poppler's own tools: always into a name nothing has
void Pdf::save(const QString &pages, const QString &to) {
    const QList<int> list = pagesOf(pages, count());
    if (list.isEmpty()) { emit told("Pages are like 1-3, 8, 12-", true, {}); return; }
    auto dir = std::make_shared<QTemporaryDir>();
    const QString out = kit::freeName(to);
    // "$1" the pages, "$2" the file, "$3" the folder apart, "$4" the new one
    QStringList numbers;
    for (int p : list) numbers << QString::number(p + 1);
    kit::run(this, {"sh", "-c", "set -e; i=0; for p in $1; do i=$((i+1)); pdfseparate -f \"$p\" -l \"$p\" \"$2\" \"$3/$(printf %06d $i).pdf\"; done; if [ $i -eq 1 ]; then cp \"$3/000001.pdf\" \"$4\"; else pdfunite \"$3\"/*.pdf \"$4\"; fi", "sh", numbers.join(' '), m_path, dir->path(), out},
        [this, dir, out, n = list.size()](int code, const QByteArray &, const QByteArray &err) {
            if (code) emit told("It could not be written: " + QString::fromUtf8(err).trimmed().section('\n', -1), true, {});
            else emit told(QString::number(n) + (n == 1 ? " page" : " pages") + " in “" + QFileInfo(out).fileName() + "”", false, out);
        }, 600);
}
void Pdf::join(const QStringList &others, const QString &to) {
    const QString out = kit::freeName(to);
    kit::run(this, QStringList{"pdfunite", m_path} + others + QStringList{out}, [this, out, n = others.size() + 1](int code, const QByteArray &, const QByteArray &err) {
        if (code) { QFile::remove(out); emit told("They could not be joined: " + QString::fromUtf8(err).trimmed().section('\n', -1), true, {}); }
        else emit told(QString::number(n) + " files in “" + QFileInfo(out).fileName() + "”", false, out);
    }, 600);
}
void Pdf::writeOn(const QVariantMap &values, const QVariantList &marks, const QString &to) {
    QHash<int, QVariant> v;
    for (auto i = values.cbegin(); i != values.cend(); ++i) v[i.key().toInt()] = i.value();
    const QString out = kit::freeName(to);
    files::pool()->start([this, flag = m_loading, path = m_path, password = m_password, v, marks, out] {
        QList<Mark> l;
        for (const QVariant &x : marks) {
            const QVariantMap m = x.toMap();
            Mark k{m["kind"].toString(), m["page"].toInt(), QRectF(m["x"].toDouble(), m["y"].toDouble(), m["w"].toDouble(), m["h"].toDouble()), m["text"].toString(), m["size"].toDouble(), QColor(m["color"].toString()), {}};
            if (k.kind == "picture") k.image = QImage(k.text);
            l << k;
        }
        const QString why = view::writeOn(path, password, out, v, l);
        deliver(flag, [this, why, out] { emit told(why.isEmpty() ? "In “" + QFileInfo(out).fileName() + "”: the one before is as it was" : "It was not written: " + why, !why.isEmpty(), why.isEmpty() ? out : QString()); if (why.isEmpty()) emit written(out); });
    });
}
static QString signatureFile() { return QDir::homePath() + "/.local/share/barch/view/signature.png"; }
QString Pdf::signature() const { return QFileInfo::exists(signatureFile()) ? signatureFile() : QString(); }
QSizeF Pdf::signatureSize() const { return QImageReader(signatureFile()).size(); }
void Pdf::keep(const QImage &i) {
    if (i.isNull()) { emit told("There is no signature in it", true, {}); return; }
    QDir().mkpath(QFileInfo(signatureFile()).path());
    if (!i.save(signatureFile())) { emit told("The signature could not be kept", true, {}); return; }
    QFile::setPermissions(signatureFile(), QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    emit signatureChanged();
}
void Pdf::sign(const QVariantList &strokes, double width) {
    QList<QList<QPointF>> l;
    for (const QVariant &s : strokes) { QList<QPointF> one; for (const QVariant &p : s.toList()) one << QPointF(p.toMap()["x"].toDouble(), p.toMap()["y"].toDouble()); if (!one.isEmpty()) l << one; }
    keep(penned(l, width));
}
void Pdf::signFrom(const QString &path) { QString error; keep(inkOnly(picture::load(path, &error))); }
void Pdf::allText(const QString &to) {
    const QString out = kit::freeName(to);
    kit::run(this, {"pdftotext", "-layout", m_path, out}, [this, out](int code, const QByteArray &, const QByteArray &err) {
        if (code) emit told("Its text could not be read: " + QString::fromUtf8(err).trimmed(), true, {});
        else emit told("Its text is in “" + QFileInfo(out).fileName() + "”", false, out);
    }, 300);
}
void Pdf::pictures(const QString &pages, const QString &dir) {
    const QList<int> list = pagesOf(pages, count());
    if (list.isEmpty()) { emit told("Pages are like 1-3, 8, 12-", true, {}); return; }
    const QString out = kit::freeName(dir);
    files::pool()->start([this, flag = m_loading, book = m_book, list, out] {
        bool ok = QDir().mkpath(out);
        for (int p : list) {
            if (!ok || *flag) break;
            ok = book->draw(p, int(book->sizes[p].width() * 200 / 72), false, 0).save(out + QString("/page %1.png").arg(p + 1, 3, 10, QChar('0')));
        }
        deliver(flag, [this, ok, out, n = list.size()] { if (ok) emit told(QString::number(n) + (n == 1 ? " picture" : " pictures") + " in “" + QFileInfo(out).fileName() + "”", false, out); else emit told("They could not be written", true, {}); });
    });
}

}  // namespace view
