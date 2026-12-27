// One look at every process, against the look before. Slow (a few hundredths of a second): on a thread of its own.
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
struct Look { double load = 0, up = 0; QList<Process> all; };          // the machine's own numbers come from Board: read once for all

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
    QElapsedTimer m_clock;
    std::unique_ptr<Card> m_card;
};

}  // namespace monitor
