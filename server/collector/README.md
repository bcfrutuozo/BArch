# The collector (the history of the house, on the NAS)

The PC runs Windows or Linux, or is off; `metrics.db` of `barch-events` only exists on one of them. This
service keeps the history where neither matters: its own container on the NAS (`barch-collector`),
standard library Python and one SQLite file that only it opens (never over SMB). Read only towards
everything it samples.

`./install.sh` copies it to the NAS and prints the container's settings; `./install.sh --firewalls` also
gives it the firewalls' keys, after the NAS's address is in each pfSense's REST API access list. On Windows,
`install-windows.ps1 [-Firewalls]` does the same copying.

## What it keeps

- **The NAS and the firewalls**, every five minutes: the metrics and events of `agent/nas.py` and
  `agent/pfsense.py`, which are copied next to it and not written again. An outage is said once, after
  three misses. A refused key is left alone for an hour, and that hour is in the database, so a container
  restarting in a loop does not get the NAS banned by the firewall's login protection.
- **What each PC sends** (`POST /api/push`): averages by the minute with their minimum and maximum, under
  the PC's name, so Windows and Linux make one series; which system it was is kept apart (`/api/hosts`).
  A push may be repeated: the same sample counts once.
- **For how long**: samples 7 days, then whole hours for 400; events 180 days. A PC has at most 400 metrics.

## API

Port 8341, header `X-Barch-Token` on every call (the service refuses to start without a token). The list is
in the docstring of `barch_collector/service.py`. Clients have the URL and the token in
`~/.config/barch/collector.json`.

## Files on the NAS

    appdata/barch-collector/app/barch_collector   the code, and app/agent the samplers (replaced by install.sh)
    appdata/barch-collector/config.json           settings (deploy/config.example.json)
    appdata/barch-collector/secrets.json          the API token (600)
    appdata/barch-collector/nas.json              Unraid's URL and key (600)
    appdata/barch-collector/pfsense.json          the firewalls' (600; no file, no firewalls)
    appdata/barch-collector/data/collector.db     the history: back it up, nothing else can rebuild it
    appdata/barch-collector-init/                 the s6 scripts (root's, read only in the container)

Tests: `python3 -m unittest discover -s tests` (`scripts/check.sh` runs them).
