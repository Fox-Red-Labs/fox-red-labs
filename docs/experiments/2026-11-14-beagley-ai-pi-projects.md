<!-- experiment
id: E356
board: BeagleY-AI
date: 2026-11-14
status: works
reached: verified
line: 10 of 11 popular Raspberry Pi self-hosting projects (Node-RED, Uptime Kuma, Syncthing, Grafana with InfluxDB and Telegraf, AdGuard Home, Jellyfin, MagicMirror in server mode, OctoPrint, Mopidy, Nextcloud) ran from their own docs on the BeagleY-AI (AM67A) and passed an API-level check from a Mac, each at 24 to 394 MB idle RAM; WireGuard through wg-easy fails as documented (no WireGuard in the kernel) and runs in userspace with four settings.
stop: none
-->
# Do popular Raspberry Pi self-hosting projects run unchanged on the BeagleY-AI (AM67A)?

**Short answer.** Yes for 10 of 11. Each started from its own docs or official image, with a fresh data folder, and answered a real API call from a Mac. WireGuard (wg-easy) does not run as documented because the Edge AI image's kernel has no WireGuard module. With the image's own `wireguard-go` and four settings, a client container on the same board brought up a tunnel and pinged through it.

Terms: [vocab](../vocab.md), [BeagleY-AI FAQ](../../beagley-ai/FAQ.md). 1 kB = 1,024 bytes. Setup: BeagleY-AI 4 GB (4 x Cortex-A53, 2,529 MB visible to Linux, no swap), BeagleBoard Edge AI image 11.00.00.08, Linux 6.12.33, docker 25.0.3, Ethernet SSH.

**Question.** Which projects people run on a Raspberry Pi can run on this board from the project's own instructions, and what does each need?

**Vendor position.** Each project publishes arm64 images or packages for 64-bit Linux; no statement about this board was looked for.

**What was tried.** One project at a time, a fresh data folder each, run by a script under the board's shared heavy-work lock: pull or build, start, time to the first answer, 120 s settle, `docker stats` and 30 s of CPU, then a check from the Mac against the board's address. Home Assistant, Pi-hole and Mosquitto were run earlier (bench/docker) and are not repeated.

**How far it got.** Ran.

| Project | Version | Result | Check from the Mac | Idle RAM | Cause tag | What changed |
|---|---|---|---|---|---|---|
| Node-RED | 5.0.9 | Runs | flow deployed through `POST /flows`, endpoint answered `{"sum":5}` | 59 MB | | none |
| Uptime Kuma | 2.5.11 | Runs | user, HTTP monitor, heartbeat up over socket.io | 138 MB | Third-party behavior | version 2 asks for a database first: `POST /setup-database` with SQLite |
| Syncthing | 2.1.7 | Runs | `/rest/noauth/health`, `/rest/system/status` with the API key | 24 MB | | none |
| Grafana, InfluxDB, Telegraf | 13.0.2, 2.9.1, 1.40.3 | Runs | Flux query through Grafana returned Telegraf's CPU idle mean | 394 MB | | three containers on one network |
| AdGuard Home | 0.107.80 | Runs | `dig` against the board answered; a custom rule gave 0.0.0.0 | 80 MB | Setup or handling | DNS port published on the board's address only |
| Jellyfin | 12.4.0 | Runs | `/health`, wizard through the API, authenticated `/System/Info` | 201 MB | | none |
| MagicMirror² server only | 2.38.0 | Runs | page 200, `/config/`, module files, socket.io | 58 MB | | `address` and `ipWhitelist` in the config, as its docs say |
| OctoPrint | 1.11.8 | Runs | `/api/version` with a key, `/api/connection` | 100 MB | Tool or docs | a pre-set key goes in `/octoprint/octoprint/config.yaml` |
| Mopidy | 3.4.2 | Runs | JSON-RPC `core.get_version`, tracklist add and count | 37 MB | Tool or docs | no official image: built from Debian's package in 273 s; MPD port needs `mopidy-mpd` |
| Nextcloud | 35.0.3 | Runs | `status.php`, OCS capabilities, WebDAV write and read back | 186 MB | | none; first start 134 s |
| wg-easy, stock | 15.5.0 | Fails | container exits: `Cannot find device "wg0"` | | Third-party behavior | kernel has no `CONFIG_WIREGUARD` |
| wg-easy, userspace | 15.5.0 | Runs with changes | tunnel to a client container on the same board, 5 of 5 pings (2.0 to 14.0 ms), HTTP over the tunnel | 61 MB | Third-party behavior | `WG_QUICK_USERSPACE_IMPLEMENTATION=wireguard-go`, `WG_I_PREFER_BUGGY_USERSPACE_TO_POLISHED_KERNEL_MODULE=1`, `/dev/net/tun`, `DISABLE_IPV6=true` |

Errors and fixes: [README](../../beagley-ai/pi-projects/README.md#what-failed-and-the-fix). Logs and scripts: `beagley-ai/pi-projects/`. Rows: `data/results/beagley-ai.csv` (`linux_app_*` tests, `linux_app_runs_unchanged`).

**The line.** Node-RED, Syncthing, Jellyfin, OctoPrint, Nextcloud and the Grafana stack need no change to their docker commands on the BeagleY-AI; the others need one first-run step or one setting; WireGuard needs the userspace path.

**Next moves.** A browser walk through each UI; a second Syncthing device; Jellyfin with a media library; a WireGuard client outside the board and a throughput number; a kernel with `CONFIG_WIREGUARD` for the fast path.

**Limits.** One run per project, no medians. Another job shared the board: it kept idle containers running and held the heavy-work lock between runs, so system-wide RAM and host idle in the logs include it, and pull times include its network use. Image tags were `latest` on 2026-11-14 (`:2` for Uptime Kuma, InfluxDB; `:15` for wg-easy); digests are in the logs. No browser opened any UI, no printer or media was attached, and the WireGuard client ran on the same board, so no packet left it. Passwords and keys in the scripts are throwaway test values. Everything started for these runs was removed afterwards.
