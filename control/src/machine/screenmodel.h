// The board's screen for QML (BoardScreen): a draft of what it should show, drawn here first, and only written to
// dashboard.json (which barch-lightsd follows) when Bruno sends it. The previews are composed from MSI's own pictures,
// kept out of the repo in ~/.local/share/barch/dashboard-previews: the backgrounds of each style, its titles, digits
// and units. A video or image of his is converted by ffmpeg into what the screen plays (H.264 baseline mp4, 400x864)
// next to them, and goes to the screen only with the rest, once.
#pragma once
#include <QObject>
#include <QProcess>
#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <qqmlintegration.h>

class ScreenModel : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(BoardScreen)
    QML_SINGLETON
    Q_PROPERTY(QVariantMap draft READ draft NOTIFY changed)
    Q_PROPERTY(QVariantMap shown READ shown NOTIFY changed)            // what the screen was last told
    Q_PROPERTY(bool pending READ pending NOTIFY changed)               // the draft differs from it
    Q_PROPERTY(QVariantList items READ items CONSTANT)                 // [{ id, label, group }]
    Q_PROPERTY(QString previews READ previews CONSTANT)                // file URL of MSI's pictures, "" if missing
    Q_PROPERTY(QVariantList clocks READ clocks CONSTANT)               // [url], styles 0..9
    Q_PROPERTY(QVariantList animations READ animations CONSTANT)       // [url], the screen's own 0..5
    Q_PROPERTY(QString picture READ picture NOTIFY pictureChanged)     // the monitoring page drawn, a data URL
    Q_PROPERTY(int page READ page WRITE setPage NOTIFY pictureChanged)
    Q_PROPERTY(int pages READ pages NOTIFY pictureChanged)
    Q_PROPERTY(bool ffmpeg READ ffmpeg CONSTANT)
    Q_PROPERTY(QString video READ video NOTIFY changed)                // the prepared video's first frame, a file URL
    Q_PROPERTY(QString converting READ converting NOTIFY convertingChanged)   // what ffmpeg is doing, "" idle
    Q_PROPERTY(QString error READ error NOTIFY convertingChanged)
public:
    explicit ScreenModel(QObject *parent = nullptr);

    QVariantMap draft() const { return m_draft; }
    QVariantMap shown() const { return m_shown; }
    bool pending() const;
    QVariantList items() const;
    QString previews() const;
    QVariantList clocks() const;
    QVariantList animations() const;
    QString picture() const { return m_picture; }
    int page() const { return m_page; }
    void setPage(int page);
    int pages() const;
    bool ffmpeg() const;
    QString video() const;
    QString converting() const { return m_converting; }
    QString error() const { return m_error; }

    Q_INVOKABLE void set(const QString &key, const QVariant &value);
    Q_INVOKABLE void toggleItem(int id);
    Q_INVOKABLE void moveItem(int id, int by);
    Q_INVOKABLE void prepare(const QString &fileUrl);          // a video or an image of his, through ffmpeg
    Q_INVOKABLE void send();                                   // the draft to the screen
    Q_INVOKABLE void discard();                                // back to what it shows

signals:
    void changed();
    void pictureChanged();
    void convertingChanged();

private:
    void load();
    void draw();
    void converted(int code);

    QVariantMap m_draft, m_shown;
    QString m_picture;
    int m_page = 0;
    QProcess m_ffmpeg;
    QString m_converting, m_error;
};
