// The lights' panel for QML. It only edits rgb.json (lightsettings.h): what paints is a service that follows
// the file, barch-lightsd on Windows (started here, and at logon), barch-rgb.service through ckb-next on Linux.
#pragma once
#include <QFileSystemWatcher>
#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QTimer>
#include <QVariantMap>
#include <qqmlintegration.h>

class Lights : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool direct READ direct CONSTANT)                          // the service is ours (Windows)
    Q_PROPERTY(bool running READ running NOTIFY runningChanged)
    Q_PROPERTY(bool control READ control NOTIFY changed)                  // off: the devices keep their own profile
    Q_PROPERTY(bool on READ on NOTIFY changed)
    Q_PROPERTY(QString color READ color NOTIFY changed)                   // a tone of the palette or #rrggbb
    Q_PROPERTY(int brightness READ brightness NOTIFY changed)
    Q_PROPERTY(QString effect READ effect NOTIFY changed)                 // static or rainbow (effect.h)
    Q_PROPERTY(int speed READ speed NOTIFY changed)                       // the rainbow's, 1 (slowest) .. 5
    Q_PROPERTY(int peripherals READ peripherals NOTIFY changed)           // the keyboard's and the mouse's brightness
    Q_PROPERTY(QVariantMap palette READ palette WRITE setPalette NOTIFY changed)
    // the Scimitar's battery as its service last read it (mousestate.h): {known, low, link, battery, text}
    Q_PROPERTY(QVariantMap mouse READ mouse NOTIFY mouseChanged)
public:
    explicit Lights(QObject *parent = nullptr);
    ~Lights() override;

    bool direct() const;
    bool running() const;
    bool control() const { return m_control; }
    bool on() const { return m_on; }
    QString color() const { return m_color; }
    int brightness() const { return m_brightness; }
    QString effect() const { return m_effect; }
    int speed() const { return m_speed; }
    int peripherals() const { return m_peripherals; }
    QVariantMap palette() const { return m_palette; }
    QVariantMap mouse() const { return m_mouse; }
    void setPalette(const QVariantMap &p);

    Q_INVOKABLE void setControl(bool v);
    Q_INVOKABLE void setOn(bool v);
    Q_INVOKABLE void setColor(const QString &v);
    Q_INVOKABLE void setBrightness(int v);
    Q_INVOKABLE void setEffect(const QString &v);
    Q_INVOKABLE void setSpeed(int v);
    Q_INVOKABLE void setPeripherals(int v);
    Q_INVOKABLE void startService();

signals:
    void changed();
    void runningChanged();
    void mouseChanged();

private:
    void load();
    void set(const QString &key, const QJsonValue &v, bool now);
    void flush();
    QString baseColor() const;
    void watch();
    void loadMouse();

    QFileSystemWatcher m_watcher;
    QTimer m_flush;
    QTimer m_check;              // whether the service came up or left, after asking it to
    QJsonObject m_pending;       // not written yet
    QVariantMap m_palette;
    QVariantMap m_mouse;
    QTimer m_mouseAge;           // a reading grows old with nothing written
    QString m_color = QStringLiteral("accent");
    int m_brightness = 100;
    QString m_effect = QStringLiteral("static");
    int m_speed = 1;
    int m_peripherals = 100;
    bool m_control = false;
    bool m_on = true;
};
