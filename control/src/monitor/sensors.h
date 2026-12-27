// Every sensor this machine lets a program read, with no root: the kernel's hwmon, the processor's clocks, NVIDIA's library, the disks,
// the network cards, the power supply over USB and the UPS. Slow (some 50 ms, the power supply more): on a thread of its own.
#pragma once
#include "proc.h"

#include <QElapsedTimer>
#include <QVariant>

#include <cmath>
#include <memory>

namespace monitor {

struct Reading {
    QString device, name, kind;          // kind: temp fan volt amp watt clock load rate data count
    double value = 0;
    double high = NAN;          // where its maker says it is too much
    QString key() const { return device + '/' + name + '/' + kind; }
};

struct Tick { quint64 read = 0, write = 0, busy = 0; };          // of a disk: bytes, and milliseconds with work to do
QHash<QString, Tick> parseTicks(const QByteArray &diskstats);          // whole disks only
double parsePressure(const QByteArray &text);          // "some avg10=": % of the time something waited
QString throttled(quint64 reasons);          // why the graphics card does not go faster, or nothing

class Sources {
public:
    Sources();
    ~Sources();
    QList<Reading> read();
    QString slowed() const { return m_slowed; }          // why the graphics card goes no faster

private:
    struct Chip { QString device, name, file, kind; double scale = 1, high = NAN; };
    struct Gpu;
    void hwmon();
    void look(QList<Reading> *out);
    QList<Chip> m_chips;
    QList<QList<int>> m_cores;          // the threads of each core
    QHash<int, int> m_ccd;          // of each core
    QList<Cpu> m_cpu;
    QHash<QString, Tick> m_ticks;
    QHash<QString, Flow> m_net;
    QHash<QString, QString> m_disks, m_cards;          // nvme0n1, enp6s0 -> what to call it
    QElapsedTimer m_clock;
    quint64 m_energy = 0, m_switches = 0, m_interrupts = 0;
    std::unique_ptr<Gpu> m_gpu;
    QString m_slowed;
    int m_count = 0, m_psuFails = 0;
    QList<Reading> m_psu;
};

}  // namespace monitor
