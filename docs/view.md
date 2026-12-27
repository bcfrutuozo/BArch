# BArch View

Pictures and PDFs in one window (`control/src/view`, `control/qml/view`; "View" in the launcher, `barch view [file]`). Linux only for now.
It is the default for both (`install.sh`, `xdg-mime`), so BArch Files, the browser's downloads and "open with" come here.

## Pictures

- JPEG, PNG, WebP, GIF (moving), SVG, TIFF, BMP, **HEIC** (the iPhone's), **AVIF**, **JPEG XL** and **camera raw**
  (`src/picture`: Qt where it can, libheif, libjxl and libraw for the rest).
- The arrows go through the folder's pictures in the order BArch Files shows; the strip at the foot has them small. Wheel or **+ −** to
  zoom, **0** fits, **1** is the real size, **F** or F11 the full screen.
- **R** turns, **M** mirrors, **C** crops. Nothing is written until **Ctrl+S**: over the file, with the old one in the trash, or
  Ctrl+Shift+S under another name.
- **A** opens light and color: light, contrast, warmth, vividness, and **Auto**. Holding **B** shows how it was. The menu has a **smaller copy**
  (to send by mail) and a **slide show**.
- **T** copies the text in it (tesseract, English and Portuguese), **Ctrl+C** the picture, **E** opens it in [BArch Shot](shot.md) to draw,
  **I** says what it is: size, camera, lens, exposure, place, date.
- **Del** sends it to the trash and goes on to the next.

A picture in HDR is shown in SDR.

## PDFs

- Read page after page, with the pages and the contents at the side; **Ctrl+F** finds across lines and without accents, F3 the next.
  **Ctrl+G** goes to a page, **D** makes the paper dark. A PDF with a password asks for it.
- Dragging selects text, Ctrl+A the page, Ctrl+C copies.
- **S** fills and signs: the form's own fields, free text, ticks, crosses, the date, a highlighter, and the **signature**, drawn with the mouse or
  taken from a photo of it on paper (kept in `~/.local/share/barch/view/signature.png`, only for this user). It is saved in a new file, and what was
  filled can still be changed in another program. It is the picture of a signature, not a digital one with a certificate.
- The menu: some pages to a new PDF (`1-3, 8, 10-`), join with others, pages as pictures, all its text to a file. The original is never
  changed.

`tests/test_view.cpp` covers the neighbors, saving, the search, the pages, joining, filling and signing.
