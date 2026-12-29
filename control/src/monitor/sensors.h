// Every sensor this machine lets a program read, with no root: the kernel's hwmon, the processor's clocks, NVIDIA's library, the disks,
// the network cards, the power supply over USB and the UPS. Slow (some 50 ms, the power supply more). barch-sensors (src/sensors)
// is the one that reads; every window and service gets it from there (feed.h). On Windows there is no such service: the Monitor reads by itself.
#pragma once
#include "proc.h"
#include "psu.h"

#include <QElapsedTimer>
#include <QSet>
#include <QVariant>

#include <cmath>
#include <memory>

namespace monitor {

struct Reading {
    QString device, name, kind;          // kind: temp fan volt amp watt clock load rate data count
    double value = 0;
    double high = NAN;          // where its maker says it is too much
    QString metric = {};          // its name in metrics.db (agent/events.py), if it is kept there
    QString key() const { return device + '/' + name + '/' + kind; }
};

struct Tick { quint64 read = 0, write = 0, busy = 0; };          // of a disk: bytes, and milliseconds with work to do
QHash<QString, Tick> parseTicks(const QByteArray &diskstats);          // whole disks only
double parsePressure(const QByteArray &text);          // "some avg10=": % of the time something waited
QString throttled(quint64 reasons);          // why the graphics card does not go faster, or nothing
QString metricOf(const Reading &r, const QString &card);          // `card`: what the graphics card is called

class Sources {
public:
    Sources();
    ~Sources();
    // all: everything; or only what the bar, the board's screen and the games' recorder show: processor, memory, graphics card, network
    QList<Reading> read(bool all = true, bool psu = true);
    QString slowed() const { return m_slowed; }          // why the graphics card goes no faster
    QString card() const;          // the graphics card's name, or nothing
    QVariantMap cardFacts() const;          // the rest of it, by nvidia-smi's names: state, link, fastest clocks, what holds it back
    bool readPsu(bool config);          // asks the power supply now
    const psu::Raw &psuRaw() const { return m_raw; }
    QString psuError() const { return m_psuError; }

private:
    struct Chip { QString device, name, file, kind; double scale = 1, high = NAN; QString metric; };
    struct Gpu;
    struct System;          // Windows: what it is asked through
    void find();
    void hwmon();
    QStringList m_there;
    void look(QList<Reading> *out, bool all);
    QList<Chip> m_chips;
    QList<QList<int>> m_cores;          // the threads of each core
    QHash<int, int> m_ccd;          // of each core
    QList<Cpu> m_cpu;
    QHash<QString, Tick> m_ticks, m_sticks;          // m_sticks: what the removable ones said at first
    QHash<QString, Flow> m_net;
    QHash<QString, QString> m_disks, m_cards;          // nvme0n1, enp6s0 -> what to call it
    QElapsedTimer m_clock, m_slow, m_psuClock, m_found;          // the slow one: what only a whole look reads
    quint64 m_energy = 0, m_switches = 0, m_interrupts = 0;
    std::unique_ptr<Gpu> m_gpu;
#ifdef _WIN32
    std::unique_ptr<System> m_system;
#endif
    QString m_slowed;
    QSet<QString> m_removable, m_turned, m_used;          // the board's fans that turned once: the others are headers with nothing in them; the sticks with something to do
    int m_psuFails = 0;
    QList<Reading> m_psu;
    psu::Raw m_raw;
    QString m_psuError;
};

}  // namespace monitor
