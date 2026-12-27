// image://thumb/<path, percent-encoded>?<modified>: a picture of an image, a video or a PDF, made off the window's thread.
// Those that take time to make are kept in ~/.cache/barch/files/thumbs.
#pragma once
#include <QQuickAsyncImageProvider>

namespace files {
class Thumbs : public QQuickAsyncImageProvider {
public:
    QQuickImageResponse *requestImageResponse(const QString &id, const QSize &size) override;
    static void clean();          // the pictures nobody asked for in two months
};
}
