# BArch Files

The file manager (`control/src/files`, `control/qml/files`; **Super+E**, "Files" in the launcher, `barch files [folder or file]`),
a program of its own on Linux and Windows, built with BArch Control. An open window takes a new address in a new tab.

## Copy, move, trash

- **Ctrl+C / Ctrl+X / Ctrl+V**, dragging (it always asks: move, copy or cancel), F5 and F6 to the other pane. **F2** renames,
  **Ctrl+Shift+N** makes a folder, **Del** sends to the trash, **Shift+Del** deletes for good (asks). A picture in the clipboard is pasted
  as a file. **Ctrl+Z** undoes the last twenty: a copy goes to the trash, a move goes back, a rename is taken back, the trash gives back.
- A name already there: replace, keep both, skip, or only the newer, for one or for all the others.
- A copy that takes more than a moment has a bar at the foot with speed, time left, pause and cancel. Closing the window does not stop it:
  it ends in the background and a notification says so.
- **Nothing is left half done under its real name**: each file is written as `.~barch-….part` and only gets its name when complete. The
  source of a move to another disk is only removed once the copy is on the disk. If the machine dies in the middle, the next start offers to
  go on from where it stopped (`~/.local/state/barch/files/jobs`).
- Each local disk has its own trash (`.Trash-1000`), so throwing away is instant; a share has none, and there it asks to delete for good.

The engine (`control/src/files/engine`, plain C++ with no Qt, the same on Windows) clones on btrfs, lets the kernel copy when it can, and
works on several files at once: as many as pays on that kind of disk (one on a USB stick, more on the NAS, up to the processor's cores on an
NVMe), found out while it runs. On slow disks it flushes as it goes, so the bar says the truth and the end does not hang.
`control/tests/engine.sh <engine_cli> [folder] [second folder]` tries it on any pair of disks: cancel, `kill -9` and go on, full disk,
strange names, holes, links, read-only folders.

## Archives

A zip, 7z, rar, tar… opens like a folder: look, preview by opening a copy, search, Ctrl+C what matters. **Extract here** makes a folder
only when there is more than one thing inside; **Compress…** takes the kind from the name (`.zip`, `.7z`, `.tar.zst`). `bsdtar` does it, and
`7z` when there is a password, which goes to it alone and is kept nowhere. An archive is never changed in place.
One opened by another program (the browser's downloads) comes here too (`barch files inside <archive>`).

## The other programs (Linux)

`barch files integrate on` (`control/desktop/files.sh`, also run by `install.sh`) makes it the default for folders, answers **"show in
folder"** (`org.freedesktop.FileManager1`) and is the **open and save dialog** of what asks xdg-desktop-portal for one (the browsers,
Electron, GTK 4, Flatpak): the same window, with its search, filters and previews, a name to save as, and a question before writing over a
file. `barch-files-bus` (`src/files/bus`) receives the requests and starts `barch-files --pick` for each. `off` gives the dialogs back to
GTK. Programs that draw their own dialog (many GTK 3 and Qt ones) keep it.

## The window

- **Sidebar**: Pinned (the home's usual folders, Nextcloud where there is `~/Nextcloud`, and what you pin with the right click), This PC (the system, the games' disk, and on Windows this PC's Linux), Devices
  (everything else that is mounted, or plugged in and one click from being so, with an eject button on what can be unplugged), Network
  (the shares of the NAS, what came from the iPhone), Trash. A bar tells how full each disk is, yellow above 85 %. It follows the
  kernel's mounts live. Ejecting one that `/etc/fstab`
  mounts (the Toolkit) only unmounts it, and a click mounts it again; any other is also powered off, and comes back when plugged in again. The Vault has no eject: the system unlocks it and uses it.
- **Address**: the arrows go through the folders it offers (the address follows), Tab takes one and goes on into it, Enter goes there; each step is a click; the empty part, or Ctrl+L, takes any address typed (`~`, relative, `file://`, `\\server\share` on
  Windows), with Tab to complete.
- **What takes room** (Ctrl+3): everything under the folder is added up, the biggest first, with a bar behind each name.
- **List, grid, two panes** (Ctrl+1, Ctrl+2, F3): the grid has pictures of images, videos and PDFs. In a git project each file says
  **new** or **changed**.
- **Panel** (F9): the selected file's picture or first lines, its facts, Open, iPhone, and its earlier versions.
- **Right click**: open, with another program, in Neovim (any text, with an extension or not), and **in Neovim as root** for `/etc/fstab`
  and the like: a terminal asks for the password and `sudoedit` opens a copy in your own Neovim, written back when it closes. A file you may
  not change has the same as a button in the panel (Linux only).
- **Trash**: open, it has **Empty the trash** and **Delete selected** (Del), both for good and both asking first; the right click on it in
  the sidebar empties it too. **Put back** returns each to where it was. `src/files/trash.cpp` does it and refuses anything not directly in a trash. The room only comes back
  when the snapshots that still hold the files expire.
- **Properties** (right click, or Alt+Enter; `agent/fileinfo.py`): kind and content, size and what it takes of the disk, when it was created,
  modified, changed and read, the owner, the group and what each may do, the package it came in, and how the disk holds it: on btrfs the
  subvolume, compression, pieces and what is shared with snapshots; on the games' disk NTFS' compression. A folder is added up while the
  window is open; a file's SHA-256 is worked out when asked. It shows, it does not change.
- **Space**: a big preview; the arrows go on to the next file. A long text is read on as you scroll (Page Down, End).
- **Compare the two** (right click on two selected texts), or **Compare** beside an earlier version: what changed, line by line, older to newer.
- Dragging over nothing selects (with Ctrl, adds to the selection). The tabs open again as they were.
- **Search** (Ctrl+F by name, with `*` and `?`, accents ignored; Ctrl+Shift+F for a piece of text inside the files, with its line),
  everywhere under the folder or only in it. The **filters** beside it (kind, size, date) also work with nothing typed: every video past 1 GB, every picture of
  this week. Hidden files only when they are shown (Ctrl+H); `.git`, binaries and texts above 32 MB are never read.
- **Ctrl+K**: every place and command by a few letters. Typing in the list goes to the next name that begins so.

In the list → enters the folder and ← goes back out, with the folder it left selected; Enter and Backspace do the same everywhere (in the
grid the arrows go to the file at the side). Others: Ctrl+T, Ctrl+W, Ctrl+Tab for tabs; Alt+Left/Right/Up and the mouse's side buttons; F4 a terminal here; Ctrl+R reads again;
Ctrl+Shift+C copies the address. What the window remembers (pins, view, order) is in `~/.local/state/barch/files.json`.

## Earlier versions

`agent/versions.py` puts together what is kept of one file, each different content once: the snapshots of its disk (snapper's `home`,
`/home/.snapshots`, hourly), the commits of its git project, and, when asked, the restic backup on the NAS. **Open** makes a read-only
copy in `~/.cache/barch/files/versions` and opens that: the file of today is never touched.

## To the iPhone

The iPhone button (`agent/drop.py offer`, through BArch Drop's service) shows a QR code: the camera opens a page of this desktop with the
files to download, pictures to hold and save to Photos. The link has a random key, works only on the home network and for 15 minutes.
Files only, not folders. Linux only: BArch Drop does not run on Windows.

## On Windows

The same window: drives instead of mounts, glyphs instead of Papirus' icons, video and PDF pictures only with `ffmpeg` and `pdftoppm` in
the PATH, earlier versions from git and the backup. No eject there.
The preview also reads UTF-16 and old accents (Latin-1), and a log with zeros in it; with nothing to show (empty, held by Windows as `pagefile.sys`
is, not a text) it says why.

**Linux (L:)**, in This PC where `~/.local/share/barch/linux-ro` is (kept outside the repo): this PC's Linux partition, read-only. Locked, a
click asks for the passphrase and opens it; its padlock closes it again, as locking Windows does (`linuxdrive.h`).

`barch-files --on` (in `control\build\windows\dist`) makes Win+E, the drives and the folders opened from the desktop or by other programs open
here (`folders_win.h`, only this user's registry); `--off` gives them back to Explorer, which goes on being the taskbar and the desktop and
opens the Recycle Bin and "show in folder". The other programs' open and save dialogs are still Windows'.

`tests/test_files.cpp` covers the rules, the trash, archives, filters and a pane over a real folder, `tests/engine.sh` the copies; `agent/tests/test_versions.py` and `test_drop.py` the rest.
