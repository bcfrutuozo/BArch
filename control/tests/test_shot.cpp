// What BArch Shot draws on a capture (src/shot/shapes.h), and the windows it offers.
#include "shapes.h"

#include <QGuiApplication>

#include <cstdio>

using namespace shot;
static int failed = 0;
static void check(const char *what, bool ok) { if (!ok) { std::printf("%s\n", what); ++failed; } }

int main(int argc, char **argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    QImage base(400, 300, QImage::Format_RGB32);
    base.fill(Qt::white);
    auto red = [](const QImage &i, int x, int y) { const QColor c = i.pixelColor(x, y); return c.red() > 200 && c.green() < 90; };
    auto one = [&](Shape s) { s.color = Qt::red; return flat(base, {s}); };

    QImage i = one({"rect", {{50, 50}, {150, 120}}, {}, 6, {}, 0});
    check("a rectangle is its edge", red(i, 100, 50) && !red(i, 100, 85));
    check("a box is all of it", red(one({"box", {{50, 50}, {150, 120}}, {}, 6, {}, 0}), 100, 85));
    i = one({"arrow", {{20, 200}, {220, 200}}, {}, 6, {}, 0});
    check("an arrow ends where it points", red(i, 60, 200) && red(i, 215, 200) && !red(i, 232, 200) && red(i, 196, 210) && !red(i, 100, 210));
    check("a step has its number", red(one({"step", {{200, 150}}, {}, 6, {}, 3}), 178, 150));
    check("nothing breaks with one point", !one({"pen", {{5, 5}}, {}, 4, {}, 0}).isNull());

    // what is hidden cannot be read: a black and white chess board becomes gray
    QImage chess(400, 300, QImage::Format_RGB32);
    for (int y = 0; y < 300; ++y) for (int x = 0; x < 400; ++x) chess.setPixel(x, y, (x / 3 + y / 3) % 2 ? 0xffffffff : 0xff000000);
    i = flat(chess, {{"hide", {{100, 100}, {300, 200}}, {}, 4, {}, 0}});
    int extremes = 0;
    for (int y = 105; y < 195; ++y) for (int x = 105; x < 295; ++x) { const int g = qGray(i.pixel(x, y)); extremes += g < 60 || g > 195; }
    check("pixelated", extremes == 0 && i.pixel(50, 50) == chess.pixel(50, 50));

    check("found by its edge", hit({"rect", {{50, 50}, {150, 120}}, {}, 4, {}, 0}, {51, 80}, 4) && !hit({"rect", {{50, 50}, {150, 120}}, {}, 4, {}, 0}, {100, 85}, 4));
    check("found along the line", hit({"line", {{0, 0}, {100, 100}}, {}, 4, {}, 0}, {52, 50}, 4) && !hit({"line", {{0, 0}, {100, 100}}, {}, 4, {}, 0}, {80, 20}, 4));
    const QPointF s = straight("rect", {0, 0}, {30, -50}), l = straight("line", {0, 0}, {100, 8});
    check("straight", s == QPointF(50, -50) && std::abs(l.y()) < 0.001);
    check("framed", framed(base, Qt::blue, Qt::blue).width() == 456 && framed(base, Qt::blue, Qt::blue).pixelColor(1, 1) == Qt::blue);

    const QByteArray monitors = R"([{"activeWorkspace":{"id":1},"specialWorkspace":{"id":0}},{"activeWorkspace":{"id":2},"specialWorkspace":{"id":0}}])";
    const QByteArray clients = R"([{"at":[14,54],"size":[800,600],"mapped":true,"hidden":false,"workspace":{"id":1},"title":"One","focusHistoryID":1},
        {"at":[0,0],"size":[10,10],"mapped":true,"hidden":false,"workspace":{"id":5},"title":"Elsewhere","focusHistoryID":0},
        {"at":[-1080,0],"size":[500,400],"mapped":true,"hidden":false,"workspace":{"id":2},"title":"Two\nlines","focusHistoryID":0},
        {"at":[0,0],"size":[500,400],"mapped":true,"hidden":true,"workspace":{"id":1},"title":"In a group","focusHistoryID":3}])";
    check("the windows one can see", boxes(clients, monitors) == "-1080,0 500x400 Two lines\n14,54 800x600 One");
    if (!failed) std::printf("shot: ok\n");
    return failed ? 1 : 0;
}
