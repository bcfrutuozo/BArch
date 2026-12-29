# Cameras (Frigate)

Records the cameras around the clock on the NAS, next to what the Cloud Key keeps: UniFi Protect goes on as it is, and hands each camera's video over RTSPS.

```
camera -> Protect (Cloud Key) -> rtsps -> Frigate (container on the NAS) -> /mnt/user/nvr/Frigate
```

- **Kept:** everything for 30 days (`record` in `deploy/config.base.yml`). Frigate deletes what is older by itself, and the oldest first if the disks fill up.
- **Decoding** is on the processor's own graphics (`renderD129`); the GTX 1080 (`renderD128`) stays Plex's and Immich's.
- **Address:** `deploy/cameras.subdomain.conf` puts it behind SWAG at `cameras.<domain>`, only for the house's network and its VPN; the name is a host override in the firewall's DNS, with no public record.
- **Not yet:** people and cars (`detect`), notices on the phone.
- The Cloud Key still has to be on: without it there is no video to record.

## Install

1. In Protect, each camera's advanced settings, turn the RTSPS output on.
2. Paste each link in `~/.config/barch/frigate-cameras.txt`, `name = link` a line (mode 600). **A link is a secret:** whoever has it sees the camera. An empty one is left out.
3. `server/frigate/install.sh`: copies the links (`appdata/frigate/cameras.env`, readable by root only), writes the settings, has Frigate check them, and starts the container. `--force` writes the settings again.

The page is `https://<the NAS>:8971`, with login; the password of `admin` is in the log of the first start. Port 5000 has no login and is not published, and the container is alone in its
network (`frigate`) so that no other one reaches it. After the first install the settings are Frigate's (its Settings page writes them), and Unraid's Docker page can edit the container.
