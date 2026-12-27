// Markdown as it is written, with its looks: headings large, marks faint, code apart. For a TextArea of plain text.
#pragma once
#include <QColor>
#include <QQuickTextDocument>
#include <QSyntaxHighlighter>
#include <QUrl>
#include <QVariant>
#include <qqmlregistration.h>

namespace notes {

class Look : public QSyntaxHighlighter {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QQuickTextDocument *document READ page WRITE setPage NOTIFY changed)
    Q_PROPERTY(QColor accent MEMBER m_accent NOTIFY changed)
    Q_PROPERTY(QColor faint MEMBER m_faint NOTIFY changed)
    Q_PROPERTY(QColor good MEMBER m_good NOTIFY changed)
    Q_PROPERTY(QColor code MEMBER m_code NOTIFY changed)
    Q_PROPERTY(QColor under MEMBER m_under NOTIFY changed)          // code's ground
    Q_PROPERTY(QString mono MEMBER m_mono NOTIFY changed)
    Q_PROPERTY(int size MEMBER m_size NOTIFY changed)
    Q_PROPERTY(QString find MEMBER m_find NOTIFY changed)

public:
    explicit Look(QObject *parent = nullptr);
    QQuickTextDocument *page() const { return m_page; }
    void setPage(QQuickTextDocument *d) { m_page = d; setDocument(d ? d->textDocument() : nullptr); emit changed(); }

signals:
    void changed();

protected:
    void highlightBlock(const QString &text) override;

private:
    QQuickTextDocument *m_page = nullptr;
    QColor m_accent, m_faint, m_good, m_code, m_under;
    QString m_mono, m_find;
    int m_size = 14;
};

// The same text read as a page: Qt makes it, this gives it room, the theme's colors and its links
class Paper : public QObject {
    Q_OBJECT
    QML_ELEMENT

public:
    using QObject::QObject;
    // colors: accent, faint, code, under
    Q_INVOKABLE void write(QQuickTextDocument *to, const QString &markdown, const QUrl &base, const QVariantMap &colors, const QString &mono, int size) const;
    Q_INVOKABLE QString print(const QString &markdown, const QUrl &base, const QString &to, const QString &title) const;          // on A4 pages, black on white: why not, or nothing
    Q_INVOKABLE void copy(const QString &markdown, const QUrl &base) const;          // with its looks, for a mail or a document
};

}  // namespace notes
