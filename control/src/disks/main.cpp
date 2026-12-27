// BArch Disks: what is in each disk, how well and how fast it is, and what is written on a stick (docs/disks.md).
//   barch-disks [/dev/sdX | image.iso]
#include "app.h"

int main(int argc, char **argv) {
    return kit::run(argc, argv, {.id = "barch-disks", .name = "BArch Disks", .uri = "BArch.Disks", .where = "The disk to show, or an image to write on one."});
}
