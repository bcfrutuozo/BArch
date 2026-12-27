// A PDF open in the window: its pages through poppler, one at a time and never in the window's thread. Reads only.
#pragma once
#include <QRectF>
#include <QMutex>
#include <QObject>
#include <QSizeF>
#include <QVariant>
#include <qqmlregistration.h>

#include <atomic>
#include <memory>

namespace poppler { class document; }

namespace view {

struct Word { QString text; QRectF at; bool space = true; };          // at: in points, from the page's top left

// the document, shared with the pictures still being drawn when the window goes on to another
struct Book {
    ~Book();
    QMutex lock;          // poppler does one thing at a time with a document
    std::unique_ptr<poppler::document> doc;
    QList<QSizeF> sizes;
    QImage draw(int page, int width, bool night, int turn);
    QList<Word> words(int page);
    static std::shared_ptr<Book> open(const QString &path, const QString &password, QString *error, bool *locked);
    static std::shared_ptr<Book> of(int id);          // of image://page/<id>/...
};
QList<QRectF> find(const QList<Word> &words, const QString &text);          // every place it is in, across words; accents ignored
QList<int> pagesOf(const QString &text, int count);          // "1-3, 8, 10-" -> 0 1 2 7 9 10...; empty when it is not that

class Pdf : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString path READ path WRITE setPath NOTIFY pathChanged)
    Q_PROPERTY(QString state_ READ state NOTIFY changed)          // "", loading, ready, locked, wrong (the password), error
    Q_PROPERTY(QString error READ error NOTIFY changed)
    Q_PROPERTY(int id_ READ id NOTIFY changed)
    Q_PROPERTY(int count READ count NOTIFY changed)
    Q_PROPERTY(QVariantList outline READ outline NOTIFY outlineChanged)          // [{title, page, depth}]
    Q_PROPERTY(QVariantList hits READ hits NOTIFY hitsChanged)          // [{page, x, y, w, h}] of the search
    Q_PROPERTY(bool searching READ searching NOTIFY hitsChanged)
    Q_PROPERTY(QVariantList fields READ fields NOTIFY fieldsChanged)          // [{page, id, kind, name, x, y, w, h, value, options, many, fixed, size}] of a form
    Q_PROPERTY(QString signature READ signature NOTIFY signatureChanged)          // the picture of it, kept on this machine only; empty: none yet

public:
    using QObject::QObject;
    ~Pdf() override;
    QString path() const { return m_path; }
    void setPath(const QString &path);
    QString state() const { return m_state; }
    QString error() const { return m_error; }
    int id() const { return m_id; }
    int count() const { return m_book ? int(m_book->sizes.size()) : 0; }
    QVariantList outline() const { return m_outline; }
    QVariantList hits() const { return m_hits; }
    QVariantList fields() const { return m_fields; }
    QString signature() const;
    bool searching() const { return m_searching != nullptr; }
    Q_INVOKABLE QSizeF pageSize(int page) const { return m_book ? m_book->sizes.value(page) : QSizeF(); }
    Q_INVOKABLE void unlock(const QString &password);
    Q_INVOKABLE void search(const QString &text);
    Q_INVOKABLE void words(int page);          // answered by wordsReady: [{t, x, y, w, h, s}]
    Q_INVOKABLE void save(const QString &pages, const QString &to);          // some of its pages as a new file
    Q_INVOKABLE void join(const QStringList &others, const QString &to);          // this one and those after it
    // into a new file: values by the field's id; marks [{kind, page, x, y, w, h, text, size, color}], a picture's text being its file
    Q_INVOKABLE void writeOn(const QVariantMap &values, const QVariantList &marks, const QString &to);
    Q_INVOKABLE void sign(const QVariantList &strokes, double width);          // [[{x, y}]]: the signature drawn
    Q_INVOKABLE void signFrom(const QString &picture);          // one on paper, in a photo
    Q_INVOKABLE QSizeF signatureSize() const;
    Q_INVOKABLE void allText(const QString &to);
    Q_INVOKABLE void pictures(const QString &pages, const QString &dir);          // each page as a PNG at 200 dpi

signals:
    void fieldsChanged();
    void signatureChanged();
    void written(const QString &file);
    void pathChanged();
    void changed();
    void outlineChanged();
    void hitsChanged();
    void wordsReady(int page, const QVariantList &words);
    void told(const QString &text, bool bad, const QString &file);

private:
    void load(const QString &password);
    void readOutline();
    QString m_path, m_state, m_error, m_password;
    int m_id = 0;
    std::shared_ptr<Book> m_book;
    std::shared_ptr<std::atomic<bool>> m_loading, m_searching;
    QVariantList m_outline, m_hits, m_fields;
    void keep(const QImage &signature);
};

}  // namespace view
