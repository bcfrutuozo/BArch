// The file in the window and its neighbors in the folder: the pictures and the PDFs, in the order BArch Files shows names.
#pragma once
#include <QObject>
#include <QQuickAsyncImageProvider>
#include <QRectF>
#include <QStringList>
#include <QTimer>
#include <QVariant>
#include <qqmlregistration.h>

#include <atomic>
#include <memory>

class QFileSystemWatcher;

namespace view {

// image://pic/<path, percent-encoded>?<revision>     image://page/<id of the PDF>/<page>/<night 0|1>/<turn>
class Pictures : public QQuickAsyncImageProvider { public: QQuickImageResponse *requestImageResponse(const QString &id, const QSize &size) override; };
class Pages : public QQuickAsyncImageProvider { public: QQuickImageResponse *requestImageResponse(const QString &id, const QSize &size) override; };

// what was done to a picture before it is saved. crop: of what is seen, 0 to 1; most: the longest side, 0 to leave it
QImage changed(const QImage &image, int turn, bool flip, const QRectF &crop, int most);

class Gallery : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString path READ path WRITE setPath NOTIFY changed)
    Q_PROPERTY(QString kind READ kind NOTIFY changed)          // "", picture, moving, pdf
    Q_PROPERTY(QStringList list READ list NOTIFY listChanged)
    Q_PROPERTY(int at READ at NOTIFY changed)
    Q_PROPERTY(QString stamp READ stamp NOTIFY changed)          // of the file now: a new one draws it again
    Q_PROPERTY(QVariantList facts READ facts NOTIFY factsChanged)          // [{k, v}]

public:
    explicit Gallery(QObject *parent = nullptr);
    ~Gallery() override;
    QString path() const { return m_path; }
    void setPath(const QString &path);
    QString kind() const { return m_kind; }
    QStringList list() const { return m_list; }
    int at() const { return int(m_list.indexOf(m_path)); }
    QString stamp() const { return m_stamp; }
    QVariantList facts() const { return m_facts; }
    Q_INVOKABLE void step(int by);
    Q_INVOKABLE void readFacts();
    Q_INVOKABLE void throwAway();          // to the trash, and on to the next
    Q_INVOKABLE void save(int turn, bool flip, const QRectF &crop, int most, const QString &to);          // to: empty to replace it, the old one in the trash
    Q_INVOKABLE void copy(int turn, bool flip, const QRectF &crop);          // the picture itself
    Q_INVOKABLE void readText();          // the words in the picture, to the clipboard
    static bool opens(const QString &name);

signals:
    void changed();
    void listChanged();
    void factsChanged();
    void told(const QString &text, bool bad);

private:
    void look();          // the folder again
    QString m_path, m_kind, m_stamp;
    QStringList m_list;
    QVariantList m_facts;
    std::shared_ptr<std::atomic<bool>> m_gone;
    QFileSystemWatcher *m_watch;
    QTimer m_later;
};

}  // namespace view
