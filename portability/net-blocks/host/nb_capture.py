#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-3-Clause
"""Hold the board's console open in one process, optionally reset the board first, and write a log whose every line
starts with the seconds since the reset (host clock). Addresses are replaced before anything is written: IPv4 as
<ip>, MAC as <mac>, and the network name as <ssid> when HOME_SSID is set. The first address seen is written to
--ip-file (a path outside the repository) so a test script can reach the board.
  nb_capture.py --port /dev/cu.usbmodemXXXX1 --baud 115200 --secs 90 --log run1.log [--reset-serial XXXX]
                [--stop-on REGEX] [--ip-file PATH]
Needs pyserial."""
import argparse, os, re, subprocess, sys, time
import serial

XDS = '/Applications/ti/ccs2101/ccs/ccs_base/common/uscif/xds110/xds110reset'
IP = re.compile(r'\b(?:\d{1,3}\.){3}\d{1,3}\b')
MAC = re.compile(r'\b(?:[0-9A-Fa-f]{2}[:-]){5}[0-9A-Fa-f]{2}\b')

def clean(line, ssid):
    line = MAC.sub('<mac>', line)
    if ssid:
        line = line.replace(ssid, '<ssid>')
    return line

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--port', required=True); ap.add_argument('--baud', type=int, default=115200)
    ap.add_argument('--secs', type=float, default=60); ap.add_argument('--log', required=True)
    ap.add_argument('--reset-serial'); ap.add_argument('--stop-on'); ap.add_argument('--ip-file')
    ap.add_argument('--keep-ips', action='store_true', help='do not mask IPv4 (only for streams that never reach a kept file)')
    a = ap.parse_args()
    ssid = os.environ.get('HOME_SSID', '')
    stop = re.compile(a.stop_on) if a.stop_on else None
    s = serial.Serial(a.port, a.baud, timeout=0.2)
    s.reset_input_buffer()
    t0 = time.time()
    if a.reset_serial:
        subprocess.run([XDS, '-s', a.reset_serial], capture_output=True, timeout=30)
        t0 = time.time()
    buf = b''; ip_seen = None
    with open(a.log, 'w') as f:
        while time.time() - t0 < a.secs:
            d = s.read(512)
            if not d:
                continue
            buf += d
            while b'\n' in buf:
                raw, buf = buf.split(b'\n', 1)
                text = raw.decode('utf-8', 'replace').rstrip('\r')
                if not text.strip():
                    continue
                m = IP.search(text)
                if m and ip_seen is None and ('addr' in text.lower() or 'ip' in text.lower()):
                    ip_seen = m.group(0)
                    if a.ip_file:
                        open(a.ip_file, 'w').write(ip_seen)
                out = clean(text, ssid)
                out = out if (a.keep_ips or 'version' in out.lower()) else IP.sub('<ip>', out)
                f.write('%8.3f %s\n' % (time.time() - t0, out)); f.flush()
                if stop and stop.search(text):
                    s.close(); return 0
    s.close()
    return 0

if __name__ == '__main__':
    sys.exit(main())
