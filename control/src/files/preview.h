// What the panel and the big preview tell about one file: its kind, its facts and, for a text, its first lines in color.
#pragma once
#include "background.h"

#include <QObject>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

namespace files {

class Preview : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString path READ path WRITE setPath NOTIFY pathChanged)
    Q_PROPERTY(QVariantMap colors READ colors WRITE setColors NOTIFY colorsChanged)
    Q_PROPERTY(QVariantMap info READ info NOTIFY infoChanged)          // name, kind, facts [{k, v}], html (its beginning), note (why there is none), icon, glyph, stamp
    Q_PROPERTY(QStringList pages READ pages NOTIFY pagesChanged)       // of a text: its pieces read so far, html the first
    Q_PROPERTY(QString rest READ rest NOTIFY pagesChanged)             // how much is still unread; empty: all of it is there

public:
    using QObject::QObject;
    ~Preview() override { for (const JobPtr &j : {m_job, m_more}) if (j) j->stopped = true; }
    QString path() const { return m_path; }
    void setPath(const QString &path);
    QVariantMap colors() const { return m_colors; }
    void setColors(const QVariantMap &c) { if (c != m_colors) { m_colors = c; emit colorsChanged(); read(); } }
    QVariantMap info() const { return m_info; }
    QStringList pages() const { return m_pages; }
    QString rest() const;
    Q_INVOKABLE void read();
    Q_INVOKABLE void more();          // the next piece

signals:
    void pathChanged();
    void colorsChanged();
    void infoChanged();
    void pagesChanged();

private:
    QString m_path;
    QVariantMap m_colors, m_info;
    QStringList m_pages;
    QString m_look;          // what the highlighting takes it for
    int m_letters = 0;       // Letters
    qint64 m_next = 0, m_size = 0;
    JobPtr m_job, m_more;
};

}  // namespace files
