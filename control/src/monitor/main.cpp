// BArch Monitor: who uses the machine, and what to do about it (docs/monitor.md).
//   barch-monitor [cpu|memory|gpu|disk|net]     sorted by it
#include "app.h"

int main(int argc, char **argv) {
    return kit::run(argc, argv, {.id = "barch-monitor", .name = "BArch Monitor", .uri = "BArch.Monitor", .where = "What to sort by: cpu, memory, gpu, disk or net.", .file = false});
}
