// The keys a bind can press. The names are ckb-next's, a position on the keyboard and not what it types (its
// "colon" is the Ç of an ABNT one), so a bind means the same key in any layout and on Linux. No Qt here.
#pragma once
#include <cstdint>
#include <span>
#include <string_view>

namespace keynames {

enum class Kind : uint8_t { Board, Media, Button, Wheel };

struct Key {
    const char *name;
    const char *label;      // empty: what the layout writes on it
    Kind kind;              // Media: sent by its virtual key, the others by their position
    uint16_t scan;          // set 1, 0xE0xx extended. Mouse buttons and the wheel: which one
    uint8_t vk;
};

std::span<const Key> all();
int find(std::string_view name);      // an index of all(), by name or alias; -1
int fromScan(uint16_t scan);
bool modifier(int key);

}  // namespace keynames
