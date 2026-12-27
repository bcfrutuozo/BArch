// BArch View: pictures and PDFs (docs/view.md).
//   barch-view [file] [--grab file.png]
#include "app.h"
#include "gallery.h"
#include "thumbs.h"

#include <QQmlApplicationEngine>

int main(int argc, char **argv) {
    return kit::run(argc, argv, {.id = "barch-view", .name = "BArch View", .uri = "BArch.View", .where = "The picture or PDF to open.", .ready = [](QQmlApplicationEngine &e) {
        e.addImageProvider("pic", new view::Pictures);
        e.addImageProvider("page", new view::Pages);
        e.addImageProvider("thumb", new files::Thumbs);
    }});
}
