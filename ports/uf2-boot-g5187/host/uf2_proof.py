#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-3-Clause
"""Host-side proof for the UF2 bootloader on a Mac. Holds the backchannel UART open in one thread and drives the drive with cp.

  uf2_proof.py run <uart port> <log prefix> [--vol G5187BOOT] [--uf2dir out/uf2] [--runs 3] [--big]
      Per run: wait for the drive; cp alpha.uf2; time cp -> first "UF2-APP alpha start" line; wait for the application's
      "requesting bootloader" line and for the drive to come back (time); cp bravo.uf2; time cp -> "UF2-APP bravo start".
      With --big the files are the big variants (alpha-big.uf2 and bravo-big.uf2, 100 kB of filler after the program).
  uf2_proof.py refuse <uart port> <log prefix> <file.uf2> [--vol ...]
      Wait for the drive, cp one file that must be refused, report whether the drive is still there, the USB id is still the
      bootloader's and the UART stayed silent for 6 s.
The drive is found by its volume name under /Volumes and by the bootloader's USB id (vendor 0xCAFE, product 0x4020) in the macOS
USB registry. No disk is formatted, erased or ejected by this script; the only write is cp of one named file onto the named volume.
"""
import argparse, os, re, select, subprocess, sys, termios, threading, time

USB_VID, USB_PID = 0xCAFE, 0x4020


def usb_devices():
    out = subprocess.run(["ioreg", "-p", "IOUSB", "-l", "-w0"], capture_output=True, text=True).stdout
    devs, cur = [], None
    for line in out.splitlines():
        if "+-o " in line:
            cur = {}; devs.append(cur)
        if cur is None: continue
        m = re.search(r'"(idVendor|idProduct)" = (\d+)', line)
        if m: cur[m.group(1)] = int(m.group(2))
    return devs


def boot_usb_present():
    return any(d.get("idVendor") == USB_VID and d.get("idProduct") == USB_PID for d in usb_devices())


class Uart(threading.Thread):
    """Reads lines from the serial port and stamps them with the monotonic clock."""
    def __init__(self, port):
        super().__init__(daemon=True)
        self.fd = os.open(port, os.O_RDONLY | os.O_NOCTTY | os.O_NONBLOCK)
        a = termios.tcgetattr(self.fd)
        a[0] = 0; a[1] = 0; a[2] = termios.CS8 | termios.CREAD | termios.CLOCAL; a[3] = 0
        a[4] = a[5] = termios.B115200; a[6][termios.VMIN] = 0; a[6][termios.VTIME] = 0
        termios.tcsetattr(self.fd, termios.TCSANOW, a)
        self.lines, self.lock, self.stop = [], threading.Lock(), False
        self.t0 = time.monotonic()

    def run(self):
        buf = b""
        while not self.stop:
            r, _, _ = select.select([self.fd], [], [], 0.02)
            if r:
                buf += os.read(self.fd, 256)
                while b"\n" in buf:
                    l, buf = buf.split(b"\n", 1)
                    with self.lock:
                        self.lines.append((time.monotonic(), l.decode("ascii", "replace").rstrip()))

    def wait_line(self, text, after, timeout):
        """Time of the first line containing text stamped at or after `after`; None on timeout."""
        end = time.monotonic() + timeout
        while time.monotonic() < end:
            with self.lock:
                for t, l in self.lines:
                    if t >= after and text in l:
                        return t
            time.sleep(0.005)
        return None

    def count_since(self, after):
        with self.lock:
            return sum(1 for t, _ in self.lines if t >= after)


def wait_volume(path, timeout=40):
    """Wait for the mounted drive. If the bootloader's USB id is present but macOS has not mounted the volume (it stays unmounted after
    an earlier diskutil unmount of the same name), mount it by its volume name with diskutil mount; nothing else is touched."""
    t0 = time.monotonic(); last = 0
    while time.monotonic() - t0 < timeout:
        if os.path.isdir(path) and os.path.exists(os.path.join(path, "INFO_UF2.TXT")):
            return time.monotonic()
        if time.monotonic() - t0 > 2.5 and time.monotonic() - last > 1.5 and boot_usb_present():
            last = time.monotonic()
            subprocess.run(["diskutil", "mount", os.path.basename(path)], capture_output=True)
        time.sleep(0.02)
    return None


def vol_gone(path, timeout=15):
    t0 = time.monotonic()
    while time.monotonic() - t0 < timeout:
        if not os.path.isdir(path):
            return time.monotonic()
        time.sleep(0.02)
    return None


def say(log, s):
    print(s, flush=True); log.write(s + "\n"); log.flush()


def copy_timed(src, dst):
    t0 = time.monotonic()
    r = subprocess.run(["cp", src, dst], capture_output=True, text=True)
    return t0, time.monotonic(), r


def read_stats(args):
    """Read the transfer statistics the bootloader keeps in its record (flash 0x1FC10: blocks, ms from the end of the first block to the
    end of the last, 80 MHz cycles inside the session code for all blocks) through the probe."""
    here = os.path.dirname(os.path.abspath(__file__))
    r = subprocess.run([os.path.join(here, "ocd.sh"), args.probe, "mdw 0x1fc00 8"], capture_output=True, text=True)
    m = re.search(r"0x0001fc00: ((?:[0-9a-f]{8} ?){8})", r.stdout + r.stderr)
    if not m: return "stats: not read"
    w = [int(x, 16) for x in m.group(1).split()]
    if w[0] != 0x52463255: return "stats: no record (%08x)" % w[0]
    blocks, ms, cyc = w[4], w[5], w[6]
    kbs = (blocks - 1) * 256 / 1024.0 / (ms / 1000.0) if ms else float("inf")
    return "stats: %d blocks accepted; end of block 1 to end of block %d: %d ms = %.1f kB/s of image; session code for all blocks: %.1f ms" % (
        blocks, blocks, ms, kbs, cyc / 80000.0)


def flush_and_unmount(vol):
    """sync, then diskutil unmount of the named volume, retried every 0.1 s for up to 8 s while the copy is still being flushed
    (diskutil refuses with rc 1 while the volume is busy). Returns (rc, seconds, text, tries). Done right after a copy that makes the
    board reboot itself, so macOS has no mounted volume left when the board vanishes. rc 0 means the volume was unmounted by us."""
    t = time.monotonic(); subprocess.run(["sync"]); tries = 0
    while True:
        tries += 1
        r = subprocess.run(["diskutil", "unmount", vol], capture_output=True, text=True)
        if r.returncode == 0 or time.monotonic() - t > 8: break
        time.sleep(0.1)
    return r.returncode, time.monotonic() - t, r.stdout.strip() + r.stderr.strip(), tries


def do_run(args):
    ser = Uart(args.uart); ser.start()
    vol = "/Volumes/" + args.vol
    log = open(args.prefix + "-run.txt", "a")
    suffix = "-big" if args.big else ""
    ok_all = True
    for r in range(1, args.runs + 1):
        say(log, "run %d" % r)
        for name, other in (("alpha", "bravo"), ("bravo", "alpha")):
            if wait_volume(vol, 40) is None:
                say(log, "  FAIL the drive %s did not appear within 40 s" % vol); ok_all = False; break
            info = open(vol + "/INFO_UF2.TXT").read().splitlines()[0]
            say(log, "  drive %s present: %r; bootloader USB id present: %s; files: %s" % (vol, info, boot_usb_present(), sorted(os.listdir(vol))))
            f = os.path.join(args.uf2dir, name + suffix + ".uf2")
            size = os.path.getsize(f)
            t0, t1, res = copy_timed(f, vol + "/")
            urc, usec, utxt, utries = flush_and_unmount(vol)
            t_unm = time.monotonic()
            say(log, "  sync and diskutil unmount: rc %d, done %.3f s after cp started, %d tries (%s)" % (urc, t_unm - t0, utries, utxt))
            tb = ser.wait_line("UF2-APP %s start" % name, t0, 60)
            if tb is None:
                say(log, "  FAIL cp %s: no banner within 25 s (cp rc %d %s)" % (os.path.basename(f), res.returncode, res.stderr.strip())); ok_all = False; break
            say(log, "  unmounted before the application's banner: %s" % ("yes" if urc == 0 and t_unm < tb else "no"))
            say(log, "  PASS cp %s (%d bytes): cp returned after %.3f s; first '%s start' banner %.3f s after cp started"
                % (os.path.basename(f), size, t1 - t0, name, tb - t0))
            if args.probe:
                say(log, "  " + read_stats(args))
            tq = ser.wait_line("UF2-APP %s requesting bootloader" % name, tb, 15)
            if tq is None:
                say(log, "  FAIL the application never requested the bootloader"); ok_all = False; break
            tv = wait_volume(vol, 40)
            if tv is None:
                say(log, "  FAIL the drive did not come back after the request"); ok_all = False; break
            say(log, "  PASS bootloader requested by the application (%s); drive back %.3f s after the request line" % (name, tv - tq))
    ser.stop = True
    say(log, "RESULT: %s" % ("PASS" if ok_all else "FAIL"))
    return 0 if ok_all else 1


def do_refuse(args):
    ser = Uart(args.uart); ser.start()
    vol = "/Volumes/" + args.vol
    log = open(args.prefix + "-refuse.txt", "a")
    if wait_volume(vol, 40) is None:
        say(log, "FAIL the drive did not appear"); return 1
    before = sorted(os.listdir(vol))
    t0, t1, res = copy_timed(args.file, vol + "/")
    subprocess.run(["sync"])
    time.sleep(6)
    still = wait_volume(vol, 5) is not None
    usb = boot_usb_present()
    banners = ser.count_since(t0)
    say(log, "cp %s: rc %d; drive still mounted: %s; bootloader USB id still present: %s; UART lines after the cp: %d; files before %s, after %s"
        % (os.path.basename(args.file), res.returncode, still, usb, banners, before, sorted(os.listdir(vol)) if still else None))
    ok = still and usb and banners == 0
    say(log, "RESULT: %s" % ("PASS (file refused, bootloader still running)" if ok else "FAIL"))
    ser.stop = True
    if still:
        r = subprocess.run(["diskutil", "unmount", vol], capture_output=True, text=True)
        say(log, "diskutil unmount after the test: rc %d" % r.returncode)
    return 0 if ok else 1


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("mode", choices=("run", "refuse"))
    ap.add_argument("uart"); ap.add_argument("prefix")
    ap.add_argument("file", nargs="?")
    ap.add_argument("--vol", default="G5187BOOT"); ap.add_argument("--uf2dir", default="out/uf2")
    ap.add_argument("--probe", default=None, help="probe serial: read the bootloader's transfer statistics after each copy")
    ap.add_argument("--runs", type=int, default=3); ap.add_argument("--big", action="store_true")
    a = ap.parse_args()
    return do_run(a) if a.mode == "run" else do_refuse(a)


if __name__ == "__main__":
    sys.exit(main())
