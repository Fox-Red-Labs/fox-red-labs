# Results: MQTT over TLS on the LP-EM-CC35X1 (2026-12-14)

Terms: [vocab](../../docs/vocab.md). 1 kB = 1,024 bytes. Nothing here ran on the board. Each line names its log.

| What | Value | Where measured | Log |
|---|---|---|---|
| Packet-level checks | 18 of 18 | Mac, C test of `mqtt_core.c` | `logs/test_mqtt_core.txt` |
| Flash used | 1,205.9 kB | linker map of the built image | `logs/size.txt` |
| RAM used (TCM_CRAM + TCM_DRAM + DRAM) | 473.1 kB | linker map | `logs/size.txt` |
| Back-off schedule, attempts 0 to 6 | 5 10 20 40 60 60 60 s | C code run on the Mac | `logs/backoff-c.txt` |
| Wrong CA | refused, verify code 20, `unable to get local issuer certificate` | Python client and broker, loopback | `logs/host-wrongca.log` |
| Good session | 10 of 10 publishes at 1 s, 1 message received, TLS 1.2 | same | `logs/host-good.log` |
| Broker down 60 s | tries 2 to 4 refused; reconnected 15 s after the restart; 10 of 10 publishes; 5 tries | same | `logs/host-reconnect.log`, `logs/host-reconnect-events.log` |
| Linker regions (kB) | FLASH_INT_VEC 8.3, FLASH_NON_SECURE 1,197.6; TCM_CRAM 2.3, TCM_DRAM 41.3, DRAM 429.5 | linker map | `logs/size.txt` |
| Board reachable | no: Toolbox could not connect, console silent at 115200 and 921600 | board on the bench | `logs/board-state-2026-12-14.txt` |
| Image preflight | refused the unsigned `.out` (vector table read as raw bytes); the signed image was not made because nothing was flashed | Mac | `logs/preflight.txt` |

Expected and not met: the expectation file's flash range was 1,230 to 1,290 kB; the image is 1,205.9 kB (cause not investigated).
Not measured: join time, TLS handshake and heap on the chip, a 5-minute run on the board, board-side reconnect, over-the-air update.
