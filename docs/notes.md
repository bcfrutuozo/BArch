# BArch Notes

Markdown files in one folder (`control/src/notes`, `control/qml/notes`; **Super+Shift+N**, "Notes" in the launcher,
`barch notes [new|today|tasks|title|file]`). Linux only for now.

The folder is `~/Nextcloud/Notes`, so the cloud and the phone have them too (`~/Documents/Notes` without Nextcloud), and is made with the first note. The
bar's **Quick Notes** (Super+N, `~/Documents/Quick Notes.md`) is always the first of the list: both edit the same file and each sees what
the other wrote.

- It saves by itself. The first line is the name, and the file follows it, with the links of the other notes; a name given by hand stays.
- The text is Markdown, painted as it is typed; **Ctrl+E** shows it read. Ctrl+B, Ctrl+I, Ctrl+H for a heading, Ctrl+Enter makes a line a task
  or ticks it; Enter goes on with a list. Pasting a picture keeps it in `attachments/`.
- `[[Another note]]` is a link (Ctrl+click), made if it does not exist; the foot says who links here. `#word` is a tag, listed at the side.
- **Today** (Ctrl+T) is the day's note, `Daily/2026-12-31.md`. **Tasks** (Ctrl+Shift+T) is every open one of every note, ticked right there; one with a
  day in it (`2026-12-31`) is put in order, and the late ones first.
- **Ctrl+F** finds in the note, whatever the accents, and **Ctrl+R** changes it for something else. Ctrl+Shift+O shows its headings at the side.
- The menu: **keep it as a PDF**, copy it with its looks for a mail, **earlier versions** (snapshots, git, the backup) with one brought back, move
  to a folder. The folders are at the side, to see only one.
- **Ctrl+Shift+F** searches every note, **Ctrl+P** goes to one by a few letters. **Ctrl+Shift+Del** sends it to the trash.
- A note changed elsewhere (the cloud, Neovim) is read again; when both sides changed, the other one is kept beside it as a file of its own.

`tests/test_notes.cpp` covers the titles, tags, links, edits, renames, the conflict, the tasks, moving and the PDF.
