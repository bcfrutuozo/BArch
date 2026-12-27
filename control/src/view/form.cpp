#include "form.h"

#include <QDir>
#include <QFile>
#include <QPainter>
#include <QPainterPath>
#include <QUrl>

#include <algorithm>
#include <functional>
#include <memory>

#undef signals          // GLib has a field with this name
#include <cairo.h>
#include <poppler.h>

namespace view {

struct Unref { void operator()(void *o) const { if (o) g_object_unref(o); } };
template <class T> using Held = std::unique_ptr<T, Unref>;

static Held<PopplerDocument> open(const QString &path, const QString &password, QString *error) {
    GError *e = nullptr;
    Held<PopplerDocument> d(poppler_document_new_from_file(QUrl::fromLocalFile(path).toEncoded().constData(), password.isEmpty() ? nullptr : password.toUtf8().constData(), &e));
    if (e) { *error = QString::fromUtf8(e->message); g_error_free(e); }
    return d;
}
static QString taken(char *s) { const QString out = QString::fromUtf8(s); g_free(s); return out; }
static PopplerRectangle there(const QRectF &r, double height) { PopplerRectangle p{}; p.x1 = r.left(); p.x2 = r.right(); p.y1 = height - r.bottom(); p.y2 = height - r.top(); return p; }
static PopplerColor ink(const QColor &c) { PopplerColor p{}; p.red = quint16(c.red() * 257); p.green = quint16(c.green() * 257); p.blue = quint16(c.blue() * 257); return p; }

static void each(PopplerDocument *d, const std::function<void(int page, double height, PopplerFormField *, const PopplerRectangle &)> &f) {
    for (int i = 0; i < poppler_document_get_n_pages(d); ++i) {
        const Held<PopplerPage> p(poppler_document_get_page(d, i));
        if (!p) continue;
        double w = 0, h = 0;
        poppler_page_get_size(p.get(), &w, &h);
        GList *l = poppler_page_get_form_field_mapping(p.get());
        for (GList *n = l; n; n = n->next) { const auto *m = static_cast<PopplerFormFieldMapping *>(n->data); f(i, h, m->field, m->area); }
        poppler_page_free_form_field_mapping(l);
    }
}
QList<Field> fieldsOf(const QString &path, const QString &password) {
    QString error;
    const auto d = open(path, password, &error);
    QList<Field> out;
    if (!d) return out;
    each(d.get(), [&](int page, double height, PopplerFormField *f, const PopplerRectangle &r) {
        Field o;
        o.page = page;
        o.id = poppler_form_field_get_id(f);
        o.name = taken(poppler_form_field_get_alternate_ui_name(f));
        if (o.name.isEmpty()) o.name = taken(poppler_form_field_get_partial_name(f));
        o.at = QRectF(QPointF(r.x1, height - r.y2), QPointF(r.x2, height - r.y1)).normalized();
        o.fixed = poppler_form_field_is_read_only(f);
        o.size = poppler_form_field_get_font_size(f);
        switch (poppler_form_field_get_field_type(f)) {
        case POPPLER_FORM_FIELD_TEXT:
            o.kind = "text";
            o.value = taken(poppler_form_field_text_get_text(f));
            o.many = poppler_form_field_text_get_text_type(f) == POPPLER_FORM_TEXT_MULTILINE;
            break;
        case POPPLER_FORM_FIELD_BUTTON: {
            const auto t = poppler_form_field_button_get_button_type(f);
            if (t == POPPLER_FORM_BUTTON_PUSH) return;
            o.kind = t == POPPLER_FORM_BUTTON_RADIO ? "radio" : "check";
            o.value = bool(poppler_form_field_button_get_state(f));
            break;
        }
        case POPPLER_FORM_FIELD_CHOICE: {
            o.kind = "choice";
            const int n = poppler_form_field_choice_get_n_items(f);
            for (int i = 0; i < n; ++i) { o.options << taken(poppler_form_field_choice_get_item(f, i)); if (poppler_form_field_choice_is_item_selected(f, i)) o.value = o.options.last(); }
            break;
        }
        case POPPLER_FORM_FIELD_SIGNATURE: o.kind = "sign"; break;
        default: return;
        }
        out << o;
    });
    // as they are read: from the top, and in a line from the left. Tab goes this way
    std::stable_sort(out.begin(), out.end(), [](const Field &a, const Field &b) { return a.page != b.page ? a.page < b.page : std::abs(a.at.center().y() - b.at.center().y()) > 6 ? a.at.y() < b.at.y() : a.at.x() < b.at.x(); });
    return out;
}

QString writeOn(const QString &path, const QString &password, const QString &to, const QHash<int, QVariant> &values, const QList<Mark> &marks) {
    QString error;
    const auto d = open(path, password, &error);
    if (!d) return error;
    each(d.get(), [&](int, double, PopplerFormField *f, const PopplerRectangle &) {
        const auto v = values.constFind(poppler_form_field_get_id(f));
        if (v == values.cend() || poppler_form_field_is_read_only(f)) return;
        switch (poppler_form_field_get_field_type(f)) {
        case POPPLER_FORM_FIELD_TEXT: poppler_form_field_text_set_text(f, v->toString().toUtf8().constData()); break;
        case POPPLER_FORM_FIELD_BUTTON: poppler_form_field_button_set_state(f, v->toBool()); break;
        case POPPLER_FORM_FIELD_CHOICE:
            for (int i = 0; i < poppler_form_field_choice_get_n_items(f); ++i) if (taken(poppler_form_field_choice_get_item(f, i)) == v->toString()) poppler_form_field_choice_select_item(f, i);
            break;
        default: break;
        }
    });
    for (const Mark &m : marks) {
        const Held<PopplerPage> page(poppler_document_get_page(d.get(), m.page));
        if (!page) continue;
        double w = 0, h = 0;
        poppler_page_get_size(page.get(), &w, &h);
        PopplerRectangle r = there(m.at, h);
        PopplerColor c = ink(m.color);
        if (m.kind == "text") {
            const Held<PopplerAnnot> a(poppler_annot_free_text_new(d.get(), &r));
            PopplerFontDescription *font = poppler_font_description_new("Noto Sans");
            font->size_pt = m.size;
            poppler_annot_free_text_set_font_desc(POPPLER_ANNOT_FREE_TEXT(a.get()), font);
            poppler_font_description_free(font);
            poppler_annot_free_text_set_font_color(POPPLER_ANNOT_FREE_TEXT(a.get()), &c);
            poppler_annot_set_contents(a.get(), m.text.toUtf8().constData());
            poppler_annot_set_border_width(a.get(), 0);
            poppler_annot_set_flags(a.get(), POPPLER_ANNOT_FLAG_PRINT);
            poppler_page_add_annot(page.get(), a.get());
        } else if (m.kind == "picture") {
            const Held<PopplerAnnot> a(poppler_annot_stamp_new(d.get(), &r));
            QImage i = m.image.convertToFormat(QImage::Format_ARGB32_Premultiplied);          // cairo's own
            if (i.isNull()) return "The picture could not be read";
            cairo_surface_t *s = cairo_image_surface_create_for_data(i.bits(), CAIRO_FORMAT_ARGB32, i.width(), i.height(), int(i.bytesPerLine()));
            poppler_annot_set_flags(a.get(), POPPLER_ANNOT_FLAG_PRINT);
            poppler_page_add_annot(page.get(), a.get());          // before its picture: put on the page after it, it forgets it and says "Draft"
            GError *e = nullptr;
            const bool ok = poppler_annot_stamp_set_custom_image(POPPLER_ANNOT_STAMP(a.get()), s, &e);
            cairo_surface_destroy(s);
            if (!ok) { const QString why = e ? QString::fromUtf8(e->message) : "The picture could not be put in"; if (e) g_error_free(e); return why; }
        } else if (m.kind == "highlight") {
            GArray *quads = g_array_new(false, false, sizeof(PopplerQuadrilateral));
            PopplerQuadrilateral q{{r.x1, r.y2}, {r.x2, r.y2}, {r.x1, r.y1}, {r.x2, r.y1}};
            g_array_append_val(quads, q);
            const Held<PopplerAnnot> a(poppler_annot_text_markup_new_highlight(d.get(), &r, quads));
            g_array_free(quads, true);
            poppler_annot_set_color(a.get(), &c);
            poppler_annot_set_flags(a.get(), POPPLER_ANNOT_FLAG_PRINT);
            poppler_page_add_annot(page.get(), a.get());
        }
    }
    const QString part = to + ".part";
    GError *e = nullptr;
    const bool ok = poppler_document_save(d.get(), QUrl::fromLocalFile(part).toEncoded().constData(), &e);
    if (e) { error = QString::fromUtf8(e->message); g_error_free(e); }
    if (ok && QFile::rename(part, to)) return {};
    QFile::remove(part);
    return error.isEmpty() ? "The file could not be written" : error;
}

// ---- a signature
static QImage cut(const QImage &i) {          // what is not empty, with a little air
    int l = i.width(), t = i.height(), r = -1, b = -1;
    for (int y = 0; y < i.height(); ++y) {
        const auto *p = reinterpret_cast<const QRgb *>(i.constScanLine(y));
        for (int x = 0; x < i.width(); ++x) if (qAlpha(p[x]) > 40) { l = std::min(l, x); r = std::max(r, x); t = std::min(t, y); b = std::max(b, y); }
    }
    return r < l ? QImage() : i.copy(QRect(QPoint(l, t), QPoint(r, b)).adjusted(-4, -4, 4, 4).intersected(i.rect()));
}
QImage inkOnly(const QImage &photo) {
    QImage i = photo.convertToFormat(QImage::Format_ARGB32);
    if (std::max(i.width(), i.height()) > 1600) i = i.scaled(1600, 1600, Qt::KeepAspectRatio, Qt::SmoothTransformation).convertToFormat(QImage::Format_ARGB32);
    if (i.isNull()) return i;
    bool holes = false;
    for (int y = 0; y < i.height() && !holes; y += 7) { const auto *p = reinterpret_cast<const QRgb *>(i.constScanLine(y)); for (int x = 0; x < i.width(); x += 7) if (qAlpha(p[x]) < 128) { holes = true; break; } }
    if (holes) return cut(i);          // it has no paper already
    // the paper is not one white: the light falls on it unevenly. Each pixel against the paper around it
    const QImage paper = i.scaled(std::max(1, i.width() / 40), std::max(1, i.height() / 40), Qt::IgnoreAspectRatio, Qt::SmoothTransformation).scaled(i.size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation).convertToFormat(QImage::Format_ARGB32);
    for (int y = 0; y < i.height(); ++y) {
        auto *p = reinterpret_cast<QRgb *>(i.scanLine(y));
        const auto *g = reinterpret_cast<const QRgb *>(paper.constScanLine(y));
        for (int x = 0; x < i.width(); ++x) {
            const int dark = qGray(g[x]) - qGray(p[x]);
            const int a = std::clamp((dark - 22) * 6, 0, 255);
            p[x] = qRgba(qRed(p[x]) * 3 / 4, qGreen(p[x]) * 3 / 4, qBlue(p[x]) * 3 / 4, a);
        }
    }
    return cut(i);
}
QImage penned(const QList<QList<QPointF>> &strokes, double width) {
    QRectF all;
    for (const auto &s : strokes) for (const QPointF &p : s) all = all.isNull() ? QRectF(p, QSizeF(0.1, 0.1)) : all.united(QRectF(p, QSizeF(0.1, 0.1)));
    if (all.isNull()) return {};
    const double k = 4, air = width * 2;          // four times the screen's, to print well
    QImage i((all.size() * k + QSizeF(air, air) * 2 * k).toSize(), QImage::Format_ARGB32);
    i.fill(Qt::transparent);
    QPainter p(&i);
    p.setRenderHint(QPainter::Antialiasing);
    p.scale(k, k);
    p.translate(QPointF(air, air) - all.topLeft());
    p.setPen(QPen(QColor(16, 28, 92), width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    for (const auto &s : strokes) {
        QPainterPath path(s.value(0));
        for (qsizetype n = 1; n + 1 < s.size(); ++n) path.quadTo(s[n], (s[n] + s[n + 1]) / 2);          // round where the mouse was sharp
        if (s.size() > 1) path.lineTo(s.last()); else path.lineTo(s.value(0) + QPointF(0.1, 0));
        p.drawPath(path);
    }
    p.end();
    return cut(i);
}

}  // namespace view
