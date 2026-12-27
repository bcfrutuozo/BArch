// BArch View (src/view, src/picture): every kind of picture there and back, what turning and cropping do, the words of a PDF.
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

int main(int argc, char **argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    QTemporaryDir dir;
    pictures(dir.path());
    edits();
    pdfs(dir.path());
    using view::pagesOf;
    check("pages", pagesOf("1-3, 8", 10) == QList<int>{0, 1, 2, 7} && pagesOf("9-", 10) == QList<int>{8, 9} && pagesOf("x", 10).isEmpty() && pagesOf("40", 10).isEmpty());
    if (!failed) std::printf("view: ok\n");
    return failed ? 1 : 0;
}
