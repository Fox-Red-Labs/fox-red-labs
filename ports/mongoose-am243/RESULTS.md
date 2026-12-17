# Mongoose 7.24 on the LP-AM243: all measurements

Three fresh RAM loads of one image, 2026-12-14. Ranges are over the 3 runs. 1 kB = 1,024 bytes; MB/s here is a million bytes a second, as the host script prints it. Terms: [vocab](../../docs/vocab.md). Logs are in `logs/`.

| Check | Result | Log |
|---|---|---|
| Host checks | 20 of 20 in each run: page, REST fields, uptime and counter against the computer's clock, 404, blobs of 0, 1 and 1 MiB (length and content), 300 and 100 requests, TCP sink byte count, SDK iperf server, MQTT count and sequence | `proof-run1.txt` to `proof-run3.txt` |
| Load to first HTTP reply | 13.32, 13.46, 13.49 s; the board's own clock reads 13,163 ms when the address appears, identical in every run and not explained | proof runs |
| Request, kept-open connection | median 1.00 ms, p95 1.08 to 1.75 ms, max 1.8 to 5.8 ms (300 per run) | proof runs |
| Request, new connection each | median 2.00 ms, p95 2.09 to 2.52 ms (100 per run) | proof runs |
| 1 MiB download | 9.85 to 9.91 MB/s median per run, best 10.01 | proof runs |
| TCP send to Mongoose's sink | 10.98 to 11.04 MB/s; all 8 MiB counted each run | proof runs |
| SDK iperf server | 93.1 Mbit/s in each run; 93.1, 93.1, 93.1 with the SDK example alone | proof runs, `baseline-iperf.txt` |
| MQTT | 60 messages in 30 s, 2.00 per second, counters consecutive; Mosquitto 2.1.4 on the Mac | proof runs |
| Uptime against the computer | 3,012 ms on the board and 3,012 ms on the computer over 3 s | proof runs |
| Core temperature | sensor 0 code 286 to 289, 31.4 to 32.1 degC through the SDK's table; not compared with another thermometer | proof runs |
| Ping | average 0.795 ms, 0.269 to 1.512, 0 of 100 lost | `ping.txt` |

## Size (linker map, `-Os`)

| Image | Load size | RAM |
|---|---|---|
| SDK example alone | 309.6 kB | 548.1 kB |
| With Mongoose and the dashboard | 370.0 kB (+60.5 kB) | 912.1 kB, of which 390.6 kB is C heap |
| Same, 146.5 kB heap | same | 668.0 kB; also 20 of 20 (`heap150k-run.txt`) |

Source: `logs/size.txt`. The packed dashboard is 6.0 kB on the wire.

## Expected before the first run (`EXPECTATION.txt`) against measured

| Item | Expected | Measured |
|---|---|---|
| Load size | 450 to 700 kB | 370.0 kB |
| RAM | 300 to 500 kB | 912.1 kB (default heap 390.6 kB, predicted 200 kB) |
| Load to first reply | 35 to 50 s | 13.3 to 13.5 s; cause of the faster DHCP not found |
| New-connection request | 2 to 6 ms | 2.00 ms |
| TCP download of 1 MB | 8 to 25 MB/s | 9.85 to 9.91 MB/s |
| MQTT in 30 s | 58 to 60 | 60 |
