// One look at the machine and at every process, against the look before. Slow (a few hundredths of a second): on a thread of its own.
#pragma once
#include "proc.h"

#include <QElapsedTimer>
#include <QVariant>

#include <memory>

namespace monitor {

struct Use {
    double cpu = 0;          // 100: one thread of the processor, whole
    double memory = 0;          // its own, in bytes: what is shared with others is not counted twice
    double gpu = 0, vram = 0;
    double read = 0, write = 0, down = 0, up = 0;          // bytes a second
    void add(const Use &o) { cpu += o.cpu; memory += o.memory; gpu += o.gpu; vram += o.vram; read += o.read; write += o.write; down += o.down; up += o.up; }
};
struct Process { int pid = 0, parent = 0; uint user = 0; QString name, title, exe; Owner owner; Stat stat; Use use; };
struct Machine {
    double cpu = 0, temp = 0, memory = 0, memoryAll = 0, swap = 0, swapAll = 0, cached = 0;
    double gpu = 0, gpuTemp = 0, watts = 0, vram = 0, vramAll = 0;
    double read = 0, write = 0, down = 0, up = 0, load = 0, up_ = 0;
    QList<double> cores;
    QString gpuName, cpuName;
};
struct Look { Machine machine; QList<Process> all; };

class Sampler {
public:
    Sampler();
    ~Sampler();
    Look look();

private:
    struct Before { quint64 start = 0, ticks = 0; Flow io; Owner owner; QString exe, title; uint user = 0; };
    struct Card;
    QHash<int, Before> m_before;
    QHash<QString, Flow> m_sockets;
    QList<Cpu> m_cpu;
    Flow m_disks, m_net;
    QStringList m_cards;
    QString m_temp, m_name;
    QElapsedTimer m_clock;
    std::unique_ptr<Card> m_card;
};

}  // namespace monitor
