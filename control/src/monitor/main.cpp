// BArch Monitor: who uses the machine, and what to do about it (docs/monitor.md).
//   barch-monitor [cpu|memory|gpu|disk|net]     the processes, sorted by it
//   barch-monitor performance|sensors|hardware
#include "app.h"

int main(int argc, char **argv) {
    return kit::run(argc, argv, {.id = "barch-monitor", .name = "BArch Monitor", .uri = "BArch.Monitor", .where = "A page (performance, sensors, hardware), or what to sort the processes by: cpu, memory, gpu, disk or net.", .file = false});
}
