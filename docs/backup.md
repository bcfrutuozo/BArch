# Backup

restic to the NAS for what the repo cannot hold, and the app to browse it.

The repo holds the configuration; `barch backup` holds the rest: secrets, per-app state and
personal files, encrypted with [restic](https://restic.net) on the NAS
(`/mnt/NASfrutuozo/organization/desktops/bcfrutuozo/restic`; another path or a restic URL goes in
`~/.config/barch/backup.conf` as `BACKUP_REPO=`). What goes in is `backup/include.txt` (SSH and
GPG keys, PIA, the API keys of `~/.config/barch` (Fragmenta, NAS, pfSense, the calendar...; not the restic password), the keyring, Firefly data and the finance ledger, browser
profiles, Parsec, Steam user data, Claude's project memory, the VM definitions dumped by
`virsh`, the secrets of projects whose code is on GitHub (`~/Source/Fragmenta/.env`), Documents,
Pictures, Videos); `exclude.txt` drops caches and sockets, and the big videos: OBS recordings and
the raw iPhone folders with their edit renders (`Videos/iPhone-*`).

Docker holds the rest of a project: before restic runs, `barch backup run` writes every running
Postgres container as a `pg_dumpall` (`<container>.sql.gz`: consistent while it runs, unlike its data
folder, and restorable into any Postgres version) and every named Compose volume as a tar
(`<volume>.tar`; anonymous volumes are test leftovers, a Postgres container's own volume is
covered by its dump) into `~/.local/state/barch/backup/docker/` (mode 700), which goes in with the
rest. Images are not saved, they rebuild (`docker compose build`/`pull`). It runs only when the
daemon is already up; a stopped container keeps its last dump, and a dump that fails is logged
without failing the backup. Restore: `barch backup restore latest .local/state/barch/backup/docker`,
then `zcat <container>.sql.gz | docker exec -i <container> psql -U postgres` into a fresh database
container and `docker run --rm -v <volume>:/v -i alpine tar -C /v -xf - < <volume>.tar`. The restic
password lives in `~/.config/barch/backup/password` and nowhere in the repo: `barch backup init`
generates it, prints it once, and it belongs in Bitwarden too, because a reinstalled machine
needs it before anything can be restored.

`barch-backup.timer` runs it daily at 13:00 (`Persistent`, so a machine that was off catches
up), keeping 14 daily, 8 weekly and 12 monthly snapshots (pruned on Sundays). The Sunday run then
verifies the repository (`restic check`): its structure, and a tenth of the data read back and
hashed, a different tenth each week (ISO week mod 10), so every pack is verified within ten weeks
without reading the whole repository over the share every time; `barch backup check [--full]`
does it now. The health widget turns yellow when the last run failed or is more than two days
old and red when the check found something wrong (the card says when it was last verified), and
a failed run or check also goes through `barch failure` like any other service. `barch backup restore latest ~/.ssh` puts the
files under `~/Restore/<snapshot>/` with their full paths, never in place.

What only root can read goes in through `barch-backup-root.timer` (system unit, daily at 12:30,
script `/usr/local/bin/barch-backup-root`, both in `system/`): iwd's saved networks (Wi-Fi
passwords, `/var/lib/iwd`), the SMB credentials, the Secure Boot keys (`/var/lib/sbctl`), the SSH host keys,
root's own keys and a `cryptsetup luksHeaderBackup` of the root disk, written as `system.tar`
and `luks-header-<device>.img` into `~/.local/state/barch/backup/root/` (owned by you, mode
600), which the 13:00 run then encrypts with the rest. Restore them with
`barch backup restore latest .local/state/barch/backup/root` and untar as root.

Not covered: the VM disk images.

## Windows

The Windows side of the dual boot has its own backup in the same repository, with the same password file (what both
systems hold is stored once): `backup/windows.sh`, in Git Bash. What goes in is `backup/include-windows.txt`; `exclude.txt`
and `exclude-windows.txt` drop the rest. Its snapshots carry the host `<computer>-windows`, because both systems have the
same computer name: `latest` and the retention of each side only see its own snapshots, and the Backup Browser shows which is which.

`bash backup/windows.sh install` creates the scheduled task **BArch Backup**: daily at 13:00, or at the next chance when the
PC was off or in Linux, as the user and with no window. Once a week it applies the same retention and check as Linux. A failure shows a
Windows notification; `status` has the last run, and what could not be read is in `~/.local/state/barch/backup/last.err`. `list` shows
the snapshots and `restore [SNAPSHOT] <path>...` puts files under `~/Restore/`, never in place. The list of installed programs
(`winget import` reads it) and the scheduled tasks the user can read are exported into the state folder first.

Not covered: files a program holds open (the Outlook data file, browser cookies), Docker Desktop's volumes, the games
themselves, the OBS recordings, and Nextcloud's folder, which its server holds.

## Backup Browser

**Backup Browser** (BArch Control's Backup section, pages in `quickshell/backup/`, "Backup Browser" in the launcher, `barch backup browse`):
the restic repository on the NAS. Status of the last run (files, data added, snapshot, next
timer), every snapshot with its summary (size on demand), and **Browse & restore**: the files
of a snapshot as a tree listed on demand (`restic ls` per folder), a search (`restic find`),
tick files or folders and Restore puts them under `~/Restore/<snapshot>-<time>/` with their full
paths, never in place; Run backup now, check and unlock open a terminal. Same repository,
password file and cache as `barch backup`; it never deletes anything.

It is on Windows too (BArch Control's Backup section): the status is that side's last run and Run backup now starts its scheduled
task. Both systems list, browse and restore the snapshots of both.
