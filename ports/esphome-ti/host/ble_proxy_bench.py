#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-3-Clause
"""Measure the CC35X1 Bluetooth proxy (or the Wi-Fi-only baseline image) from the computer.

  ble_proxy_bench.py <probe serial> <mdns name> <minutes> <log prefix> [--api] [--no-reset] [--ping-interval S] [--fast-ping]

Holds the console open in one process (log lines get seconds since the reset, addresses and the network name masked),
waits for the board's address by mDNS, then pings it every PING_INTERVAL_S (1 s by default) for <minutes> and, with --api, also subscribes to the
board's native API Bluetooth advertisement stream (aioesphomeapi) and counts what arrives per minute. Writes
<prefix>-console.log, <prefix>-ping.log (summary only), <prefix>-api.log. Run with the ESPHome venv's python for --api.
Needs pyserial.

Load on the network (2026-12-08): the ping is the only traffic this script adds besides the board's own, 1 echo request and 1 reply a
second by default (2 small frames a second between the computer and the board; the access point relays both). The first
measurements ran at 0.2 s (5 a second) for 5 minutes; to repeat that on a network you may load, pass --ping-interval 0.2 --fast-ping
(without --fast-ping an interval under 1 s is refused). The mDNS wait below sends one lookup every 2 s for at most 90 s. Run this
on a guest or isolated network. --api adds one TCP connection to the board and receives its advertisement stream (about 40 a second
at the rate measured on 2026-12-07, in batches), so that one load is real and is named in the README."""
PING_INTERVAL_S = 1.0
import asyncio, os, re, socket, subprocess, sys, threading, time
import serial

XDS = '/Applications/ti/ccs2101/ccs/ccs_base/common/uscif/xds110/xds110reset'
IP = re.compile(r'\b(?:\d{1,3}\.){3}\d{1,3}\b')
MAC = re.compile(r'\b(?:[0-9A-Fa-f]{2}[:-]){5}[0-9A-Fa-f]{2}\b')
ANSI = re.compile(r'\x1b\[[0-9;]*m')

def main():
    probe, host, minutes, prefix = sys.argv[1], sys.argv[2], float(sys.argv[3]), sys.argv[4]
    use_api = '--api' in sys.argv
    ssid = os.environ.get('WIFI_SSID', os.environ.get('HOME_SSID', ''))     # only used to mask the network name in the logs
    interval = PING_INTERVAL_S
    if '--ping-interval' in sys.argv: interval = float(sys.argv[sys.argv.index('--ping-interval') + 1])
    if interval < 1.0 and '--fast-ping' not in sys.argv:
        print('ping interval %.2f s is under 1 s: pass --fast-ping to confirm the network may take %.0f packets a second' % (interval, 1 / interval)); return 2
    ser = serial.Serial('/dev/cu.usbmodem%s1' % probe, 115200, timeout=0.3)
    ser.reset_input_buffer()
    if '--no-reset' not in sys.argv:
        subprocess.run([XDS, '-s', probe], capture_output=True, timeout=30)
    t0 = time.time(); stop = threading.Event()

    def reader():
        buf = b''
        with open(prefix + '-console.log', 'w') as f:
            while not stop.is_set():
                d = ser.read(512)
                if not d: continue
                buf += d
                while b'\n' in buf:
                    raw, buf = buf.split(b'\n', 1)
                    txt = ANSI.sub('', raw.decode('utf-8', 'replace').rstrip('\r'))
                    if not txt.strip() or 'VLAN packet' in txt and len(txt) < 90: continue
                    txt = MAC.sub('<mac>', txt)
                    if ssid: txt = txt.replace(ssid, '<ssid>')
                    txt = re.sub(r"SSID: .*", "SSID: <ssid>", IP.sub('<ip>', txt))
                    f.write('%8.1f %s\n' % (time.time() - t0, txt)); f.flush()
    th = threading.Thread(target=reader, daemon=True); th.start()

    ip = None
    while time.time() - t0 < 90 and not ip:
        try: ip = socket.gethostbyname(host)
        except OSError: time.sleep(2)
    if not ip:
        print('no address for', host); stop.set(); return 1
    print('board up %.1f s after reset' % (time.time() - t0))
    time.sleep(2)

    api_counts = {}
    async def api():
        import aioesphomeapi
        cli = aioesphomeapi.APIClient(ip, 6053, None)
        await cli.connect(login=True)
        seen = {'n': 0, 'macs': set(), 'bthome': 0}
        def cb(adv):
            seen['n'] += 1; seen['macs'].add(adv.address)
            for u in getattr(adv, 'service_data', []) or []:
                if 'fcd2' in str(u.uuid).lower(): seen['bthome'] += 1
        def raw_cb(advs):
            for a in advs.advertisements:
                seen['n'] += 1; seen['macs'].add(a.address)
        try: cli.subscribe_bluetooth_le_raw_advertisements(raw_cb)      # the proxy advertises raw advertisements only
        except Exception as e: print('subscribe error', e)
        t1 = time.time(); last = 0; m = 0
        with open(prefix + '-api.log', 'w') as f:
            f.write('API connected; subscribed to the Bluetooth advertisement stream\n')
            while time.time() - t1 < minutes * 60:
                await asyncio.sleep(60 if time.time() - t1 + 60 <= minutes * 60 else max(1, minutes * 60 - (time.time() - t1)))
                m += 1
                f.write('minute %d: %d advertisements received, %d distinct addresses so far (%.0f s)\n' % (m, seen['n'] - last, len(seen['macs']), time.time() - t1)); f.flush()
                last = seen['n']
            f.write('total %d advertisements in %.0f s, %d distinct addresses\n' % (seen['n'], time.time() - t1, len(seen['macs'])))
        await cli.disconnect()

    count = int(minutes * 60 / interval)
    ping = subprocess.Popen(['ping', '-i', '%g' % interval, '-c', str(count), '-q', ip], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    if use_api:
        try: asyncio.run(api())
        except Exception as e: open(prefix + '-api.log', 'a').write('API error: %r\n' % (e,))
    out = ping.communicate()[0]
    open(prefix + '-ping.log', 'w').write(out.replace(ip, '<board>'))
    stop.set(); th.join(2)
    print(out.replace(ip, '<board>')[-300:])

if __name__ == '__main__':
    sys.exit(main())
