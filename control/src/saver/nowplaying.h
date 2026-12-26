// What Windows says is playing (the system's media controls), for the lock screen's music widget: only the title and whether it
// plays, asked every few seconds.
#pragma once
#include <QObject>
#include <QString>
#include <QTimer>
#include <qqmlintegration.h>

class NowPlaying : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString title READ title NOTIFY changed)
    Q_PROPERTY(bool playing READ playing NOTIFY changed)
public:
    explicit NowPlaying(QObject *parent = nullptr);
    QString title() const { return m_title; }
    bool playing() const { return m_playing; }

signals:
    void changed();

private:
    void ask();

    QTimer m_timer;
    QString m_title;
    bool m_playing = false, m_asking = false;
};
