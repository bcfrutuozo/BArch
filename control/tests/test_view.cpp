// BArch View (src/view, src/picture): every kind of picture there and back, what turning and cropping do, the words of a PDF.
#include "form.h"
#include "gallery.h"
#include "pdf.h"
#include "picture.h"

#include <QElapsedTimer>
#include <QFile>
#include <QGuiApplication>
#include <QPainter>
#include <QPdfWriter>
#include <QProcess>
#include <QTemporaryDir>

#include <cstdio>
#include <functional>

static int failed = 0;
static void check(const char *what, bool ok) { if (!ok) { std::printf("%s\n", what); ++failed; } }
static bool until(const std::function<bool()> &f) {
    QElapsedTimer t;
    t.start();
    while (!f() && t.elapsed() < 10000) QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    return f();
}
static bool near(QColor a, QColor b) { return std::abs(a.red() - b.red()) + std::abs(a.green() - b.green()) + std::abs(a.blue() - b.blue()) < 40; }

// red on the left, blue on the right, a green corner at the top left
static QImage sample() {
    QImage i(200, 100, QImage::Format_RGB32);
    i.fill(Qt::blue);
    QPainter p(&i);
    p.fillRect(0, 0, 100, 100, Qt::red);
    p.fillRect(0, 0, 40, 40, Qt::green);
    return i;
}

static void pictures(const QString &dir) {
    const QString png = dir + "/a.png";
    QString error;
    check("saves a png", picture::save(sample(), png, &error));
    for (const QString &e : {"jpg", "webp"}) {
        check("saves", picture::save(sample(), dir + "/a." + e, &error));
        const QImage i = picture::load(dir + "/a." + e, &error);
        check(qPrintable("reads " + e), i.size() == QSize(200, 100) && near(i.pixelColor(20, 20), Qt::green) && near(i.pixelColor(150, 50), Qt::blue));
    }
    const QList<QStringList> made{{"heif-enc", "-q", "95", png, "-o", dir + "/a.heic"}, {"avifenc", png, dir + "/a.avif"}, {"cjxl", png, dir + "/a.jxl"}};
    for (QStringList c : made) {
        const QString file = c.last(), tool = c.takeFirst();
        if (QProcess::execute("sh", QStringList{"-c", "command -v \"$0\" >/dev/null && \"$0\" \"$@\" >/dev/null 2>&1", tool} + c) != 0) { std::printf("skipped: no %s\n", qPrintable(tool)); continue; }
        const QImage i = picture::load(file, &error);
        check(qPrintable("reads " + file.section('.', -1)), i.size() == QSize(200, 100) && near(i.pixelColor(20, 20), Qt::green) && near(i.pixelColor(80, 80), Qt::red) && near(i.pixelColor(150, 50), Qt::blue));
    }
    // a camera held on its side says so in the file
    QImage lying = sample();
    lying.save(dir + "/t.jpg");
    if (QProcess::execute("sh", {"-c", "exiftool -q -n -Orientation=6 -overwrite_original \"$0\"", dir + "/t.jpg"}) == 0) check("stands up", picture::load(dir + "/t.jpg", &error).size() == QSize(100, 200));
    QFile f(dir + "/bad.jpg");
    if (f.open(QIODevice::WriteOnly)) f.write("not a picture");
    f.close();
    error.clear();
    check("a broken one says why", picture::load(dir + "/bad.jpg", &error).isNull() && !error.isEmpty());
    check("shrinks", std::max(picture::load(png, &error, 50).width(), 1) <= 100);
}

static void edits() {
    const QImage a = view::changed(sample(), 1, false, QRectF(0, 0, 1, 1), 0);          // a quarter to the right
    check("turned", a.size() == QSize(100, 200) && near(a.pixelColor(80, 20), Qt::green) && near(a.pixelColor(50, 180), Qt::blue));
    const QImage b = view::changed(sample(), 0, true, QRectF(0, 0, 1, 1), 0);
    check("mirrored", near(b.pixelColor(180, 20), Qt::green) && near(b.pixelColor(20, 50), Qt::blue));
    const QImage c = view::changed(sample(), 0, false, QRectF(0.5, 0, 0.5, 1), 0);
    check("cropped", c.size() == QSize(100, 100) && near(c.pixelColor(0, 0), Qt::blue));
    const QImage d = view::changed(sample(), 1, false, QRectF(0, 0, 1, 0.5), 0);          // the piece is of the picture as seen
    check("turned, then cropped", d.size() == QSize(100, 100) && near(d.pixelColor(80, 20), Qt::green) && near(d.pixelColor(50, 90), Qt::red));
    check("smaller", view::changed(sample(), 0, false, QRectF(0, 0, 1, 1), 50).width() == 50);
}

static void pdfs(const QString &dir) {
    const QString file = dir + "/b.pdf";
    {
        QPdfWriter w(file);
        QPainter p(&w);
        QFont font("Noto Sans");
        font.setPointSize(20);
        p.setFont(font);
        for (int i = 1; i <= 3; ++i) { p.drawText(500, 1000, QString("Alpha beta page%1").arg(i)); if (i == 2) p.drawText(500, 2000, "Coração azul"); if (i < 3) w.newPage(); }
    }
    view::Pdf pdf;
    QString said, made;
    bool bad = false;
    QObject::connect(&pdf, &view::Pdf::told, [&](const QString &t, bool b, const QString &f) { said = t; bad = b; made = f; });
    pdf.setPath(file);
    check("opens", until([&] { return pdf.state() == "ready"; }) && pdf.count() == 3);
    pdf.search("CORACAO");
    check("finds without accents", until([&] { return !pdf.searching() && pdf.hits().size() == 1; }) && pdf.hits().value(0).toMap()["page"].toInt() == 1);
    pdf.search("beta page");
    check("finds two words", until([&] { return !pdf.searching() && pdf.hits().size() == 3; }));
    QVariantList words;
    QObject::connect(&pdf, &view::Pdf::wordsReady, [&](int, const QVariantList &l) { words = l; });
    pdf.words(0);
    check("words", until([&] { return words.size() == 3; }) && words.value(2).toMap()["t"].toString() == "page1");
    pdf.save("2-", dir + "/c.pdf");
    check("some pages", until([&] { return !said.isEmpty(); }) && !bad);
    if (bad) std::printf("  %s\n", qPrintable(said));
    view::Pdf two;
    two.setPath(made);
    check("two of them", until([&] { return two.state() == "ready"; }) && two.count() == 2);
    said.clear();
    pdf.join({made}, dir + "/d.pdf");
    check("joined", until([&] { return !said.isEmpty(); }) && !bad);
    view::Pdf five;
    five.setPath(made);
    check("five of them", until([&] { return five.state() == "ready"; }) && five.count() == 5);
}

// a form of one page as small as one can be: a line of text, a box, a list
static QByteArray form() {
    const QList<QByteArray> objects{"<</Type/Catalog/Pages 2 0 R/AcroForm<</Fields[5 0 R 6 0 R 7 0 R]/DR<</Font<</Helv 4 0 R>>>>/DA(/Helv 0 Tf 0 g)>>>>", "<</Type/Pages/Kids[3 0 R]/Count 1>>",
        "<</Type/Page/Parent 2 0 R/MediaBox[0 0 400 300]/Resources<</Font<</Helv 4 0 R>>>>/Annots[5 0 R 6 0 R 7 0 R]>>", "<</Type/Font/Subtype/Type1/BaseFont/Helvetica/Encoding/WinAnsiEncoding>>",
        "<</Type/Annot/Subtype/Widget/FT/Tx/T(name)/Rect[50 200 300 220]/F 4/P 3 0 R/DA(/Helv 12 Tf 0 g)>>",
        "<</Type/Annot/Subtype/Widget/FT/Btn/T(agree)/Rect[50 150 65 165]/F 4/P 3 0 R/V/Off/AS/Off/AP<</N<</Yes 8 0 R/Off 9 0 R>>>>>>",
        "<</Type/Annot/Subtype/Widget/FT/Ch/Ff 131072/T(city)/Opt[(Recife)(Olinda)]/Rect[50 100 200 120]/F 4/P 3 0 R/DA(/Helv 12 Tf 0 g)>>",
        "<</Type/XObject/Subtype/Form/BBox[0 0 15 15]/Length 23>>stream\n0 0 15 15 re 0 0 0 rg f\nendstream", "<</Type/XObject/Subtype/Form/BBox[0 0 15 15]/Length 0>>stream\n\nendstream"};
    QByteArray out = "%PDF-1.7\n", table;
    for (int i = 0; i < objects.size(); ++i) { table += QByteArray::number(out.size()).rightJustified(10, '0') + " 00000 n \n"; out += QByteArray::number(i + 1) + " 0 obj\n" + objects[i] + "\nendobj\n"; }
    const qsizetype at = out.size();
    return out + "xref\n0 10\n0000000000 65535 f \n" + table + "trailer<</Size 10/Root 1 0 R>>\nstartxref\n" + QByteArray::number(at) + "\n%%EOF\n";
}
static void writing(const QString &dir) {
    const QString in = dir + "/form.pdf", out = dir + "/filled.pdf";
    { QFile f(in); (void)f.open(QIODevice::WriteOnly); f.write(form()); }
    const auto fields = view::fieldsOf(in, {});
    check("the fields of a form", fields.size() == 3 && fields[0].kind == "text" && fields[0].name == "name" && fields[0].at == QRectF(50, 80, 250, 20) && fields[1].kind == "check" && !fields[1].value.toBool() && fields[2].kind == "choice" && fields[2].options == QStringList{"Recife", "Olinda"});
    if (qEnvironmentVariableIsSet("BARCH_LOOK")) for (const auto &f : fields) std::printf("  %s %s %g %g %g %g %s %s\n", qPrintable(f.kind), qPrintable(f.name), f.at.x(), f.at.y(), f.at.width(), f.at.height(), qPrintable(f.value.toString()), qPrintable(f.options.join('|')));
    if (fields.size() != 3) return;
    QImage paper(600, 300, QImage::Format_RGB32);          // a signature on paper, one side of it in the shade
    for (int y = 0; y < 300; ++y) for (int x = 0; x < 600; ++x) paper.setPixel(x, y, qRgb(250 - x / 6, 250 - x / 6, 245 - x / 6));
    { QPainter p(&paper); p.setPen(QPen(QColor(20, 30, 90), 5)); p.drawLine(150, 200, 450, 120); }
    const QImage ink = view::inkOnly(paper);
    check("only the ink stays", ink.width() > 290 && ink.width() < 330 && ink.height() < 110 && qAlpha(ink.pixel(5, 5)) == 0 && qAlpha(ink.pixel(ink.width() / 2, ink.height() / 2)) > 200);
    check("drawn with the mouse", !view::penned({{{10, 10}, {40, 60}, {90, 20}}}, 3).isNull() && view::penned({}, 3).isNull());
    const QByteArray before = [&] { QFile f(in); (void)f.open(QIODevice::ReadOnly); return f.readAll(); }();
    const QString why = view::writeOn(in, {}, out, {{fields[0].id, "João Conceição"}, {fields[1].id, true}, {fields[2].id, "Olinda"}}, {{"text", 0, QRectF(50, 20, 200, 20), "Cópia única", 12, Qt::darkBlue, {}}, {"picture", 0, QRectF(250, 220, 100, 50), {}, 0, {}, ink}, {"highlight", 0, QRectF(50, 20, 80, 14), {}, 0, Qt::yellow, {}}});
    check("written", why.isEmpty());
    if (!why.isEmpty()) std::printf("  %s\n", qPrintable(why));
    check("the one before is as it was", before == [&] { QFile f(in); (void)f.open(QIODevice::ReadOnly); return f.readAll(); }());
    const auto now = view::fieldsOf(out, {});
    check("and the fields keep it", now.size() == 3 && now[0].value == "João Conceição" && now[1].value.toBool() && now[2].value == "Olinda");
    QString error;
    bool locked = false;
    const auto book = view::Book::open(out, {}, &error, &locked);
    const QImage seen = book ? book->draw(0, 800, false, 0) : QImage();
    const auto dark = [&](QRect r) { int n = 0; for (int y = r.top(); y < r.bottom(); ++y) for (int x = r.left(); x < r.right(); ++x) n += qGray(seen.pixel(x, y)) < 140; return n; };
    check("it is seen on the page", seen.width() == 800 && dark({100, 160, 500, 40}) > 100 && dark({100, 270, 30, 30}) > 300 && dark({500, 440, 200, 100}) > 200 && dark({100, 40, 300, 36}) > 60);
    // the signature's own blue where its line passes, and paper beside it; no frame around the text
    const auto blue = [&](QRect r) { int n = 0; for (int y = r.top(); y < r.bottom(); ++y) for (int x = r.left(); x < r.right(); ++x) { const QRgb c = seen.pixel(x, y); n += qBlue(c) > qRed(c) + 25; } return n; };
    check("the signature is the picture", seen.width() == 800 && blue({500, 440, 200, 100}) > 200 && dark({505, 445, 60, 25}) == 0);
    check("no frame", dark({300, 38, 190, 44}) == 0);
    if (qEnvironmentVariableIsSet("BARCH_LOOK")) seen.save(qEnvironmentVariable("BARCH_LOOK"));
}
static void light() {
    QImage i(2, 1, QImage::Format_RGB32);
    i.setPixel(0, 0, qRgb(60, 60, 60)); i.setPixel(1, 0, qRgb(200, 100, 50));
    const auto at = [&](const view::Tune &t, int x) { return view::tuned(i, t).pixel(x, 0); };
    check("as it is", view::tuned(i, {}) == i);
    check("light", qRed(at({0.5, 0, 0, 0}, 0)) > 80 && qRed(at({-0.5, 0, 0, 0}, 0)) < 45);
    check("no color", [&] { const QRgb p = at({0, 0, 0, -1}, 1); return qAbs(qRed(p) - qBlue(p)) <= 1; }());
    check("warm", qRed(at({0, 0, 1, 0}, 0)) > qBlue(at({0, 0, 1, 0}, 0)) + 10);
    QImage night(100, 100, QImage::Format_RGB32);
    for (int y = 0; y < 100; ++y) for (int x = 0; x < 100; ++x) night.setPixel(x, y, qRgb(x / 2, x / 2, x / 2));
    check("a dark one gets light", view::better(night).light > 0.1 && view::better(night).contrast > 0.2);
}

int main(int argc, char **argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    QTemporaryDir dir;
    pictures(dir.path());
    edits();
    pdfs(dir.path());
    writing(dir.path());
    light();
    using view::pagesOf;
    check("pages", pagesOf("1-3, 8", 10) == QList<int>{0, 1, 2, 7} && pagesOf("9-", 10) == QList<int>{8, 9} && pagesOf("x", 10).isEmpty() && pagesOf("40", 10).isEmpty());
    if (qEnvironmentVariableIsSet("BARCH_FORM")) { QFile f(qEnvironmentVariable("BARCH_FORM")); (void)f.open(QIODevice::WriteOnly); f.write(form()); }
    if (!failed) std::printf("view: ok\n");
    return failed ? 1 : 0;
}
