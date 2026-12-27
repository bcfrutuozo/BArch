// The captures of BArch Shot kept over the other windows (docs/shot.md): one program for all of them, each its own window.
//   barch-pin <picture>
#include "app.h"

int main(int argc, char **argv) { return kit::run(argc, argv, {.id = "barch-pin", .name = "BArch Pin", .uri = "BArch.Pin", .where = "The picture to keep on the screen."}); }
