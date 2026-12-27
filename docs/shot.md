# BArch Shot

A capture of the screen and what is drawn on it (`control/src/shot`, `control/qml/shot`; **Print**, "Shot" in the launcher).
Linux only: it takes them with `grim` and `slurp`.

```
barch shot region [seconds]    # a click takes a window, dragging takes an area
barch shot window [seconds]    # the focused window
barch shot screen [seconds]    # the focused screen
barch shot pin [seconds]       # an area, kept on the screen over the other windows
barch shot <picture>           # draws on that one
barch shot                     # the ones already taken
```

A capture is saved in `~/Pictures/Screenshots` before anything else and opened. **Print** takes an area or a window, **Shift+Print** the whole
screen, and so do the Control Center's Screenshot and the voice ("tira um print"). **Super+Print** only copies an area, opening and saving nothing.

**Ctrl+Print** keeps an area on the screen (`control/src/pin`), where it was, over the other windows and on every workspace; in Shot, the pin or F keeps
what is open, with what was drawn. Drag it; the wheel changes its size and Ctrl+wheel how much it shows; two clicks, its own size or half; Ctrl+C
copies it; Esc or the middle button closes it. As many as wanted, one program for all of them. It never takes the focus when it opens.

- Tools: arrow, line, rectangle, ellipse, pen, marker, text, numbered steps, **hide** (big squares of one color each, so what was there is not
  in the file that goes out), a filled box, crop. Keys 1 to 8 pick the color; Shift keeps a line straight and a rectangle square.
- **Magnifier** (M): from what it looks at to where it goes; it never shows what is hidden or covered. **Spotlight** (S): the rest goes dark, and
  several add up. **Ruler** (U), in the picture's pixels. **Dropper** (I): the pixels around the pointer, and a click copies the color's code.
- **Ctrl+wheel** goes nearer, up to 16 times, to draw with care; the wheel or the middle button moves; Ctrl+0 shows all of it, Ctrl+1 its own size.
- Ctrl+V opens the picture that was copied, Ctrl+D makes another like the selected one.
- What was drawn is an object until it is saved: click it to move, Del to remove, the arrow keys to nudge, Ctrl+Z and Ctrl+Y.
- **Enter** or Ctrl+C copies it, **Ctrl+S** saves over it (the plain one goes to the trash), Ctrl+Shift+S under another name.
- It also reads the text (OCR) or the QR code in it, puts an edge around it to show it to others, and sends it to the iPhone.

`tests/test_shot.cpp` covers the drawing and the windows offered to `slurp`.
