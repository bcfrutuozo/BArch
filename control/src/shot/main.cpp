// BArch Shot: a capture of the screen, and what is drawn on it (docs/shot.md).
//   barch-shot region|window|screen [seconds]     takes one and opens it
//   barch-shot pin [seconds]                      takes an area and keeps it over the other windows
//   barch-shot <picture>                          draws on that one
//   barch-shot                                    the ones already taken
#include "app.h"
#include "shots.h"
#include "thumbs.h"

#include <QCoreApplication>
#include <QQmlApplicationEngine>

#include <cstdio>
#include <unistd.h>

int main(int argc, char **argv) {
    return kit::run(argc, argv, {.id = "barch-shot", .name = "BArch Shot", .uri = "BArch.Shot", .where = "The picture to draw on; or region, window or screen to take one, pin to keep one on the screen, and in how many seconds.",
        .ready = [](QQmlApplicationEngine &e) { e.addImageProvider("thumb", new files::Thumbs); },
        .command = [](const QStringList &args) {
            const QString mode = args.value(0);
            if (mode != "region" && mode != "window" && mode != "screen" && mode != "pin") return -1;
            QString error;
            const QString path = shot::take(mode == "pin" ? "region" : mode, args.value(1).toInt(), &error);
            if (path.isEmpty()) { if (error.isEmpty()) return 0; std::fprintf(stderr, "%s\n", qPrintable(error)); return 1; }
            const QByteArray self = (mode == "pin" ? QCoreApplication::applicationDirPath() + "/barch-pin" : QCoreApplication::applicationFilePath()).toLocal8Bit(), file = path.toLocal8Bit();
            execl(self.constData(), self.constData(), file.constData(), nullptr);          // from the start, as if it had been given the picture
            return 1;
        }});
}
