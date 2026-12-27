// What the machine is made of: read once, from /sys, the firmware's tables udev already read, lspci and the screens' own EDID. No root.
#pragma once
#include <QByteArray>
#include <QObject>
#include <QVariant>
#include <qqmlregistration.h>

#include <memory>

namespace monitor {

struct Screen { QString maker, name; int year = 0, week = 0, wide = 0, high = 0, bits = 0; double hz = 0, cmWide = 0, cmHigh = 0, nits = 0, black = 0, fullNits = 0; bool hdr = false; };
bool parseEdid(const QByteArray &edid, Screen *out);
QString pcieSaid(const QString &speed, const QString &width);          // "32.0 GT/s PCIe", "16" -> "PCIe 5.0 x16"
QList<QVariantMap> parseModules(const QByteArray &udev);          // of `udevadm info` on the DMI: {slot, size, type, speed, runs, part, ranks, volts}
QVariantList inventory();          // [{title, icon, about, rows: [{k, v, bad}]}]. A second or so

class Hardware : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QVariantList parts READ parts NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)

public:
    using QObject::QObject;
    ~Hardware() override { *m_gone = true; }
    QVariantList parts() const { return m_parts; }
    bool busy() const { return m_busy; }
    Q_INVOKABLE void look();
    Q_INVOKABLE QString text() const;          // all of it, as Markdown
    Q_INVOKABLE bool save(const QString &file) const;

signals:
    void changed();

private:
    QVariantList m_parts;
    bool m_busy = false;
    std::shared_ptr<bool> m_gone = std::make_shared<bool>(false);
};

}  // namespace monitor
