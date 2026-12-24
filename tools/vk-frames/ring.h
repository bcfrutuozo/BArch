// The frames' times as the layer leaves them and control/src/perf/game_linux.cpp reads them: CLOCK_MONOTONIC, in ns.
// Only the layer writes. Sixteen seconds at 500 frames a second; it is read once a second.
#pragma once
#include <stdint.h>
#ifdef __cplusplus
#include <atomic>
#define BARCH_ATOMIC(T) std::atomic<T>
#else
#include <stdatomic.h>
#define BARCH_ATOMIC(T) _Atomic(T)
#endif

#define BARCH_RING_PATH "/dev/shm/barch-frames-%d"
#define BARCH_RING_MAGIC 0x31464142u          // "BAF1"
#define BARCH_RING_FRAMES 8192u

struct barch_ring {
    uint32_t magic, spare;
    BARCH_ATOMIC(uint64_t) next;              // frames so far
    BARCH_ATOMIC(uint64_t) ns[BARCH_RING_FRAMES];
};
