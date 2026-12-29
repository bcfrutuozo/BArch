// What the machine is made of: read once, from /sys, the firmware's tables udev already read, lspci and the screens' own EDID (on
// Windows the firmware itself, the registry and the devices). No root.
#pragma once
#include <QByteArray>
#include <QMap>
#include <QObject>
#include <QVariant>
#include <qqmlregistration.h>

#include <memory>

namespace monitor {

struct Screen {
    QString maker, name, input, sound; int year = 0, week = 0, wide = 0, high = 0, bits = 0, code = 0, slowest = 0, lines = 0; double hz = 0, cmWide = 0, cmHigh = 0, nits = 0, black = 0, fullNits = 0, gamma = 0, srgb = 0, p3 = 0; bool hdr = false;
    QStringList hdrKinds, colors, can;
};
bool parseEdid(const QByteArray &edid, Screen *out);
QString pcieSaid(const QString &speed, const QString &width);          // "32.0 GT/s PCIe", "16" -> "PCIe 5.0 x16"
QList<QVariantMap> parseModules(const QByteArray &udev);          // of `udevadm info` on the DMI: {slot, size, type, speed, runs, part, ranks, volts}
struct Slots { double most = 0; QString corrects; };          // the memory's, all together
Slots parseArray(const QByteArray &udev);
struct Firmware {
    struct Slot { QString name, kind; int lanes = 0, bus = -1, place = -1; };          // place: device << 3 | function of the port it hangs from
    QString maker, board, version, bios, date, biosMaker, product, socket, sound; int romKb = 0, clock = 0, fastest = 0, major = 0, minor = 0; Slots memory; QList<QVariantMap> modules; QList<Slot> places; QStringList plugs;
};
Firmware parseSmbios(const QByteArray &table);          // the firmware's own tables (Windows): the board, and the same of each stick
struct Spd {          // a DDR5 stick, by its own word
    struct Profile { QString name; int speed = 0, cl = 0, rcd = 0, rp = 0, ras = 0, rc = 0; double rfc = 0, vdd = 0, vddq = 0, vpp = 0; };          // turns of the clock; tRFC in ns
    QString kind, maker, part, made, chips, stepping, hub, power, revision;
    int gigabits = 0, wide = 0, groups = 0, banks = 0, ranks = 0, channels = 0, bits = 0, corrects = 0;
    double bytes = 0;
    QList<Profile> profiles;
};
bool parseSpd(const QByteArray &spd, Spd *out);
QString chipMaker(int bank, int id);          // JEDEC's number of a maker
struct Health { int warning = 0; double temperature = 0; int spare = 0, spareLow = 0, worn = 0; double read = 0, written = 0, busy = 0, starts = 0, hours = 0, unsafe = 0, errors = 0, logged = 0, hot = 0, critical = 0; };          // bytes, minutes, hours
bool parseSmart(const QByteArray &log, Health *out);          // an NVMe's log page 2
struct Sort { QString word; uint icon = 0; };
Sort sortOf(const QString &name, const QStringList &classes = {});          // what a device is, by the classes USB gives its interfaces ("03/01": a keyboard) and by its name
struct Usb { QString id, chip, name, maker, vendor; double speed = 0; bool hub = false; uint icon = 0; };          // id: 10-3.2, as Linux says it; chip: the controller's address; vendor: 0bda
// how they hang from each other: [{id, up, level, hub, name, maker, glyph, speed}], what hangs before what it hangs from never. The two halves of a USB 3 hub, one in each speed's bus, are one
QVariantList wiresOf(const QList<Usb> &l, const QMap<QString, QString> &chips);          // chips: address -> name
QString usbMaker(const QString &said, const QString &known);          // by what the device says, or by who has its number when it says nothing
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
