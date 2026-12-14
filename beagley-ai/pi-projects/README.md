# Raspberry Pi self-hosting projects on the BeagleY-AI

**Short answer.** 10 of 11 projects ran from their own docs, and each passed a scripted check from a Mac: an API call beyond a page load. 4 of the 10 needed no change at all (Node-RED, Syncthing, Jellyfin, Nextcloud); the other 6 needed one setting or step (Uptime Kuma, Grafana stack, AdGuard Home, MagicMirror, OctoPrint, Mopidy) (last column). The 11th, WireGuard through wg-easy, fails as documented because the Edge AI image's kernel has no WireGuard module (`CONFIG_WIREGUARD is not set`). It works in userspace with four settings, added one failure at a time (last row and the failure table). Idle RAM stays under 400 MB for every project, including the three-container Grafana stack.

Terms: [docs/vocab.md](../../docs/vocab.md). 1 kB = 1,024 bytes. Board: BeagleY-AI 4 GB (AM67A, 4 x Cortex-A53), BeagleBoard Edge AI image 11.00.00.08, Linux 6.12.33, docker 25.0.3, 2,529 MB visible to Linux, no swap. All images are the registries' own arm64 builds. Date: 2026-11-14. Run page: [docs/experiments/2026-11-14-beagley-ai-pi-projects.md](../../docs/experiments/2026-11-14-beagley-ai-pi-projects.md). Home Assistant, Pi-hole and Mosquitto ran earlier: bench/docker/.

| Project | Version | Runs? | Health check from the Mac | Idle RAM | Change versus the Pi instructions |
|---|---|---|---|---|---|
| Node-RED | 5.0.9 | Yes | UI 200; flow deployed with `POST /flows`, endpoint answered `{"sum":5}` | 59 MB | None |
| Uptime Kuma | 2.5.11 | Yes | Setup, login and an HTTP monitor over socket.io; heartbeat read back as up (status 1, 200 OK) | 138 MB | Version 2 asks for a database first: `POST /setup-database` with SQLite (the browser wizard does the same) |
| Syncthing | 2.1.7 | Yes | GUI 200; `/rest/noauth/health` OK; `/rest/system/status` with the API key | 24 MB | None |
| Grafana + InfluxDB + Telegraf | 13.0.2 + 2.9.1 + 1.40.3 | Yes | Grafana ran a Flux query through its data source and returned Telegraf's CPU idle mean (93.69 %) | 394 MB (three containers) | Three `docker run` commands on one network; data source provisioned from a file |
| AdGuard Home | 0.107.80 | Yes | Setup through `/control/install/configure`; `dig` against the board answered; a custom rule changed the answer to 0.0.0.0 | 80 MB with the default blocklist, 32 MB without | DNS port published on the board's own address, not all addresses (the resolver on the image holds 127.0.0.53:53; plain `-p 53:53` was not tried) |
| Jellyfin | 12.4.0 | Yes | `/health` Healthy; setup wizard finished through the API; authenticated `/System/Info` | 201 MB | None. No media, no transcoding |
| MagicMirror² (server only) | 2.38.0 | Yes | Page 200; `/config/` lists the modules; module files and socket.io answer | 58 MB | `address: "0.0.0.0"` and `ipWhitelist: []` in the config, as the MagicMirror docs say for remote access |
| OctoPrint | 1.11.8 | Yes | UI 200; `/api/version` with an API key; `/api/connection` state Closed (no printer) | 100 MB | One setting: a pre-set API key must sit at `/octoprint/octoprint/config.yaml` inside the image's data folder |
| Mopidy | 3.4.2 | Yes | Web 200; JSON-RPC `core.get_version`; a track added to the tracklist and counted | 37 MB | No official image: built from Debian's apt package in a container (273 s). The MPD front end (`mopidy-mpd`) was not installed, so port 6600 refused |
| Nextcloud | 35.0.3 | Yes | `status.php` installed true; OCS capabilities with login; a WebDAV file written and read back identical | 186 MB | None (SQLite from the image's defaults). First start 134 s because it installs itself |
| WireGuard (wg-easy) | 15.5.0 | **No** as documented; **partly** with changes | Stock: container exits at start. Changed: server and a client container on the same board brought up a tunnel, 5 of 5 pings, then an HTTP request over it | 61 MB (server) | Kernel path fails. Userspace path needs `WG_QUICK_USERSPACE_IMPLEMENTATION=wireguard-go`, `WG_I_PREFER_BUGGY_USERSPACE_TO_POLISHED_KERNEL_MODULE=1`, `--device /dev/net/tun` and `DISABLE_IPV6=true` |

Pull, image size, first-answer time and idle CPU for every row are in `data/results/beagley-ai.csv` (tests `linux_app_pull_s`, `linux_app_image_mb`, `linux_app_ready_s`, `linux_app_ram_mb`, `linux_app_idle_pct`, and `linux_app_runs_unchanged`; `yes` there means the project ran with the changes in the last column, not that nothing was changed).

## What failed, and the fix

| Where | Error | Fix |
|---|---|---|
| wg-easy, stock | `Cannot find device "wg0"`, `ip link add dev wg0 type wireguard`: `Unknown device type`; the fallback prints `Unable to access interface: Protocol not supported` | The kernel has no WireGuard. The image carries `wireguard-go`; set `WG_QUICK_USERSPACE_IMPLEMENTATION=wireguard-go` and `WG_I_PREFER_BUGGY_USERSPACE_TO_POLISHED_KERNEL_MODULE=1`, and add `--device /dev/net/tun` |
| wg-easy, userspace | `ip6tables ... can't initialize ip6tables table 'nat'` (the kernel has no IPv6 NAT) | `DISABLE_IPV6=true` |
| wg-easy client, userspace | `ip -6 rule add ...: RTNETLINK answers: Not supported` for a client config with `::/0` | Limit the client's `AllowedIPs` to the tunnel network for this test; a route-everything client was not run |
| Uptime Kuma 2 | The first check found `{"type":"setup-database"}` and no socket.io | `POST /setup-database` with `{"dbConfig":{"type":"sqlite"}}` |
| Uptime Kuma 2, health script | `setup` and `login` calls returned nothing | The server registers its socket handlers a few seconds after the socket opens; the check waits 4 s. User setup is slow on the A53 cores (a bcrypt hash), so the check waits up to two minutes |
| OctoPrint | `403` with a key placed in `/octoprint/config.yaml` | The image's base folder is `/octoprint/octoprint/` |
| AdGuard Home, first check | A custom rule on `frl-blocked.test` did not change the answer | A rule on `example.org` did (0.0.0.0); no cause was found for the `.test` name |
| MagicMirror first check | `/modules/default/clock/clock.js` returned 404 | Wrong URL: version 2.38 serves default modules at `/defaultmodules/<name>/<name>.js` |

Failed first attempts are kept: `logs/<project>-attempt*.log`.

## Before you leave one running

These runs were short tests on a bench network, so most projects ran with their first-start defaults. Node-RED's editor answered anyone who could reach the board; MagicMirror ran with an empty `ipWhitelist`. For anything that stays up: set Node-RED's `adminAuth` in `settings.js`, keep MagicMirror's `ipWhitelist` to your own network, publish ports on one interface (`BIND=<board address>` in `scripts/nodered.sh`, or `-p <address>:<port>:<port>`), and do not expose these ports to the internet. The WireGuard health script prints client names only; the private and preshared keys in its logs are replaced with `<hidden>`.

## Method and limits

- `run_project.sh <name>` copies `scripts/lib.sh` and `scripts/<name>.sh` to the board and runs it under `flock /run/frl-heavy.lock`. The script pulls (or builds), starts with a fresh data folder, times the first answer with `date +%s.%N`, waits 120 s, then reads `docker stats` and the container's cgroup CPU time over 30 s, and `/proc/stat` over the same 30 s. It prints `READY_FOR_HEALTH`; the driver then runs `health/<name>.sh` on the Mac against the board's address and lets the script clean up. One project ran at a time.
- Run `BOARD_IP=<board address> ./run_project.sh nodered` from this folder with `ssh beagley` working: an entry named `beagley` in `~/.ssh/config` for the board's address and root login.
- Idle RAM is `docker stats` (MiB) summed over the project's containers, no browser or client connected, nothing stored. Idle CPU is in the results file as host idle share; the container's own CPU was 0 to 1.8 percent of one core for every project (1.75 percent Node-RED, 1.53 Jellyfin, 1.40 the Grafana stack).
- Another job shared the board: it held the board's lock file (`/run/frl-heavy.lock`) between these runs and kept idle voice containers running, so whole-system "used" RAM and host idle in the logs include them. Pull times depend on the registry and that job's network traffic. The cold pull of Node-RED took 118 s on a first try and 79 s in the kept run; image-cache effects are not removed.
- One run per project. Timings are single runs and not medians.
- Version tags were `latest` (`:2` for Uptime Kuma, `:15` for wg-easy, `:2` for InfluxDB) on 2026-11-14. To get the same build, pull by the digest in each log's `PULL` line. Sizes are MB as `docker stats` prints MiB, so 1 MB here is 1,024 kB.
- AdGuard Home and Pi-hole on this board: the Pi-hole port 53 entry in [../FAQ.md](../FAQ.md) shows the same conflict with the image's resolver.
- Not tested: a browser rendering any UI, Jellyfin media or transcoding, a printer, MagicMirror on a screen, Syncthing between two devices, Nextcloud with a real database, a WireGuard client outside the board, WireGuard speed.
- The scripted checks use throwaway passwords and keys that exist only in these scripts and for the length of each run. LAN addresses in the logs are replaced by `<board>`, `<mac>`, `<bridge>` and `<tunnel ...>`.
- Left on the board afterwards: nothing from these runs. Every container, image, network and data folder was removed.

## Files

| File | Use |
|---|---|
| `run_project.sh` | Mac side driver |
| `scripts/lib.sh`, `scripts/<project>.sh` | board side, one per project (`grafana.sh` runs the three-container stack, `wireguard.sh` runs the stock and userspace parts) |
| `health/<project>.sh` | Mac side API checks |
| `logs/<project>.log`, `logs/<project>-health.log` | the kept run; `logs/*-attempt*.log` are earlier tries |
