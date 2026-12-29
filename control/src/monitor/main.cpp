// BArch Monitor: who uses the machine, and what to do about it (docs/monitor.md).
//   barch-monitor [cpu|memory|gpu|disk|net]     the processes, sorted by it
//   barch-monitor performance|sensors|hardware
#include "app.h"

#ifdef _WIN32
#include "process_win.h"

#include <QQmlApplicationEngine>
#include <QQuickImageProvider>
#include <QUrl>

namespace {
class Pictures : public QQuickImageProvider {          // the icon inside a program's file
public:
    Pictures() : QQuickImageProvider(Image) {}
    QImage requestImage(const QString &id, QSize *size, const QSize &wanted) override {
        const QImage i = monitor::windows::picture(QUrl::fromPercentEncoding(id.toLatin1()), wanted.width() > 0 ? wanted.width() : 48);
        if (size) *size = i.size();
        return i;
    }
};
}
#endif

int main(int argc, char **argv) {
    return kit::run(argc, argv, {.id = "barch-monitor", .name = "BArch Monitor", .uri = "BArch.Monitor", .where = "A page (performance, sensors, hardware), or what to sort the processes by: cpu, memory, gpu, disk or net.", .file = false,
#ifdef _WIN32
        .ready = [](QQmlApplicationEngine &e) { e.addImageProvider("program", new Pictures); }
#endif
    });
}
