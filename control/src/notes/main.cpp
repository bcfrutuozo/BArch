// BArch Notes: Markdown files in one folder (docs/notes.md).
//   barch-notes [new|"title or file"]
#include "app.h"

int main(int argc, char **argv) {
    return kit::run(argc, argv, {.id = "barch-notes", .name = "BArch Notes", .uri = "BArch.Notes", .where = "The note to open: its title or its file; new for a new one.", .file = false});
}
