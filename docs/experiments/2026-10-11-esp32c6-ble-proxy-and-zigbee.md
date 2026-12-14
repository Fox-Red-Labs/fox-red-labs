<!-- experiment
id: E43
board: ESP32-C6-DevKitC-1
date: 2026-10-11
status: line found
reached: boot
line: One ESPHome image can hold the Bluetooth proxy and a Zigbee end device on the ESP32-C6. The end device never joined with the proxy scanning all the time or with Wi-Fi alone, while the Zigbee-only image joined in 6 s. With the Zigbee end device searching for a network, the proxy heard 10 percent fewer advertisements: 727 against 804 per 10 s.
stop: unknown
-->
# Can one ESP32-C6 (ESP32-C6-DevKitC-1) be a Bluetooth proxy and a Zigbee end device at once?

**Short answer.** Not yet: we could not get it to join, and the combined image was never tried after a clean flash. In ESPHome 2026.9.1 on this one board, with one run per image, the Zigbee end device (a battery-style device that joins a network and does not route) never joined ZHA, Home Assistant's Zigbee integration. The Zigbee-only image joined 5.8 s after boot. While the Zigbee half only searches, the proxy hears about 10 percent fewer advertisements. The rest is under "How far it got".

Other results: removing Bluetooth and keeping Wi-Fi did not help; the same board also failed to find Wi-Fi with no Bluetooth component at all (see the FAQ entry on `No networks found`), so the 12 s resets below may be that problem and not Zigbee. Not tested. A scan cut to a tenth of the time was tried only with an invalid permit. 5.8 s is boot to join by the device's log; 6.4 s is to the entities in Home Assistant (`data/results/esp32c6.csv`). Test host: a Mac running ESPHome.

Terms: [vocab](../vocab.md). 1 kB = 1,024 bytes. The ESP32-C6 has one 2.4 GHz radio front end that Wi-Fi, Bluetooth and 802.15.4 (Zigbee, Thread) share by taking turns.

**Question.** Does a Bluetooth proxy board also work as a Zigbee end device, and what does each cost the other?

**Vendor position.** ESP-IDF's coexistence table (ESP-IDF 5.5 programming guide, "RF Coexistence") marks Bluetooth scanning with an 802.15.4 end device as supported with conditions, and with a router as not supported. ESPHome's Zigbee component page says Wi-Fi in station mode with an end device works fine.

**What was tried.** ESPHome 2026.9.1, ESP-IDF 5.5.5, one board. The images are `esp32c6/proxy/frl-ble-proxy-count.yaml`, `frl-ble-proxy-zigbee.yaml`, `frl-wifi-zigbee.yaml` and `frl-esphome-zigbee.yaml`. The advertisement counter is `on_ble_advertise`, printed every 10 s with a phase label that alternates every 60 s. Zigbee "fast" reports a counter each second, and "idle" reports nothing.

| Image | Flash | Static RAM | Result |
|---|---|---|---|
| Proxy plus counter, no Zigbee (baseline; sizes of the plain proxy build) | 1.40 MB | 179 kB | 804 advertisements per 10 s over 16 windows, standard deviation 17 |
| Proxy plus Zigbee end device, scanning all the time | 1.59 MB | 194 kB | never joined (); 727 per 10 s over 18 windows, standard deviation 38, idle 726 and fast 727 |
| The same with a 30 ms scan window in 320 ms | 1.59 MB | 194 kB | join not tested, permit call refused, see below; 120 per 10 s; board reset about every 55 s () |
| Wi-Fi plus Zigbee end device, no Bluetooth | 1.01 MB | 154 kB | never joined, board reset about every 12 s () |
| Zigbee end device alone, the first Zigbee experiment | 492 kB | 82.7 kB | joined 5.8 s after boot (device log) |

Joining: ZHA was opened with `zha.permit` at the start of each try (250 s, except the two tries noted below). The combined image was flashed, without erasing, onto a board that had joined with the Zigbee-only image. It kept its network data and printed `The BDB Device Reboot failed with status(0x03), please retry` every 1.6 s for 60 s (read on the console; that log was not saved). The 30 ms window try and the first Wi-Fi-only try used a 300 s permit. Home Assistant rejects that, because the limit is 254 s, so they did not count. The Wi-Fi-only image was repeated with 250 s. The 30 ms try was not repeated.

Saved: the 804 and 727 averages (`esp32c6/bench/RESULTS-esp32c6.md`, method notes and `data/results/esp32c6.csv`), the baseline, combined-image and Zigbee-only sizes. Read on the console and not saved: the standard deviations, the phase split, 120 per 10 s, the reset intervals and the Wi-Fi plus Zigbee image's sizes. Problems and fixes are in [the ESP32-C6 FAQ](../../esp32c6/FAQ.md#esphome-zigbee-and-thread).

**How far it got.** Boot, Wi-Fi, API connection to Home Assistant and the proxy ran in the first image. Zigbee appeared to reach the network search and stop there. No traffic could be compared with the Zigbee side joined. So "with and without Zigbee traffic" became "without the Zigbee stack, and with it searching". That gave 804 against 727 advertisements per 10 s, a drop of 9.6 percent. The fast and idle phases did not differ because nothing was joined to report.

**The line.** The end device's search for a network ends with `Failed to join network with status(0x03)` at every try with the proxy scanning all the time. The Bluetooth scan was ESPHome's default for a proxy: the window is raised to the interval, so the receiver is on all the time. With a 30 ms window, 9 percent, the join was not tested. In the full-scan case the only evidence of what the 802.15.4 receiver heard is the status code. Two images reset: the 30 ms window one and the Wi-Fi-only one. Each restarts through a software reset a moment after a Wi-Fi disconnect. There is no panic text in the log (`rst:0xc (SW_CPU)`). The cause was not isolated. The Zigbee-only image had neither problem.

**Next.** Erase the flash and retry the combined image (it was flashed over old network data, so the result is untested after a clean flash), repeat the 30 ms window with a 250 s permit, and the Wi-Fi-only image after erasing flash.

**Ask.** Has anyone run ESPHome's Zigbee end device together with Wi-Fi on an ESP32-C6 that joined? What did you change?
