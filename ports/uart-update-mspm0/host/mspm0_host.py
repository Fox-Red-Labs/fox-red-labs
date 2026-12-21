#!/usr/bin/env python3
"""Run one of the AM13 port's host scripts unchanged against the LP-MSPM0G5187.

  python3 host/mspm0_host.py <script> [its own arguments]       script = uu.py | proof.py | reset_test.py | measure.py (looked up in ../uart-update-am13/host)

The AM13 scripts need one thing from the board: a reset through the probe that does not halt the core (class uu.Resetter). On the AM13 that is TI's OpenOCD with
the AM13 connection file. Here the class is replaced before the script runs: xPack OpenOCD attaches over SWD to the G5187 with its examine-start reset hook removed
(so attaching does not reset or halt the core) and a write of SYSRESETREQ to the Cortex-M AIRCR (0xE000ED0C) is sent over its Tcl port at the moment wanted.
  RESET=xds110 (default): TI's xds110reset, which pulses the reset line through the probe. RESET=sysresetreq: the AIRCR write described above. The AIRCR write was the AM13 port's
  choice, but on this board it sometimes leaves the core in a HardFault (see README); the reset line never did. OCD = xPack OpenOCD folder (default ~/xpack-openocd-0.12.0-7).
Everything else, the wire protocol, the proof steps and the reset test, is the AM13 script as it is.
"""
import os, runpy, subprocess, sys, time, zlib
HERE = os.path.dirname(os.path.abspath(__file__))
AM13 = os.path.join(HERE, "..", "..", "uart-update-am13", "host")
sys.path.insert(0, AM13)
import uu


class Resetter:
    def __init__(self, serial_no, here=None):
        import socket
        self.mode = os.environ.get("RESET", "xds110"); self.serial = serial_no
        if self.mode == "xds110":
            self.p = None; return
        ocd = os.environ.get("OCD", os.path.expanduser("~/xpack-openocd-0.12.0-7"))
        port = 6700 + zlib.crc32(serial_no.encode()) % 200      # own Tcl port per probe, so two probes never meet on one
        self.p = subprocess.Popen([ocd + "/bin/openocd", "-s", ocd + "/openocd/scripts", "-c", "adapter driver xds110", "-c", "adapter serial " + serial_no, "-c", "adapter speed 2500",
                                   "-c", "set DAP_SWD_ID 0x6ba02477", "-f", "target/ti_mspm0.cfg", "-c", "mspm0x.cpu configure -event examine-start {}",
                                   "-c", "gdb_port disabled", "-c", "telnet_port disabled", "-c", "tcl_port %d" % port, "-c", "catch {init}", "-c", "mspm0x.cpu arp_examine"],
                                  stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        for _ in range(100):
            try:
                self.s = socket.create_connection(("127.0.0.1", port)); break
            except OSError:
                if self.p.poll() is not None:
                    raise RuntimeError("OpenOCD did not start (probe busy or chip not answering)")
                time.sleep(0.1)
        else:
            raise RuntimeError("OpenOCD Tcl port did not open")

    def cmd(self, c):
        self.s.sendall(c.encode() + b"\x1a"); d = b""
        while not d.endswith(b"\x1a"):
            d += self.s.recv(4096)
        return d[:-1].decode()

    def reset(self):
        if self.mode == "xds110":
            xr = os.environ.get("XDS110RESET", "/Applications/ti/ccs2101/ccs/ccs_base/common/uscif/xds110/xds110reset")
            return subprocess.run([xr, "-s", self.serial], capture_output=True, text=True).stdout
        return self.cmd("mww 0xE000ED0C 0x05FA0004")

    def close(self):
        if self.p is None:
            return
        try:
            self.cmd("shutdown")
        except Exception:
            pass
        try:
            self.p.wait(5)
        except Exception:
            self.p.kill()


uu.Resetter = Resetter

# KEEP_CONSOLE=1 (used for the reset test only): the AM13 host throws away console text that arrives while it waits for a frame (read_frame resets its buffer when it sees no
# start byte). In the reset test a reset in the middle of an update makes the chip print its start-up banner exactly then, so the banner is lost and the check reports a missing
# banner for a chip that is running. With this switch the discarded text is kept (cleared when a push starts) and watch() returns it first, as if it had been read there.
if os.environ.get("KEEP_CONSOLE"):
    _orig_read, _orig_push, _orig_watch = uu.Link.read_frame, uu.push, uu.watch
    _kept = bytearray()

    def read_frame(self, timeout):
        t0 = time.time()
        while time.time() - t0 < timeout:
            self.buf += self.s.read(self.s.in_waiting or 1)
            i = self.buf.find(bytes([uu.SOF]))
            if i < 0:
                _kept.extend(self.buf); self.buf = b""
                continue
            _kept.extend(self.buf[:i]); self.buf = self.buf[i:]
            if len(self.buf) < 4:
                continue
            n = self.buf[2] | self.buf[3] << 8
            if len(self.buf) < 4 + n + 4:
                continue
            body = self.buf[1:4 + n]
            if uu.crc32(body) == int.from_bytes(self.buf[4 + n:8 + n], "little"):
                self.buf = self.buf[8 + n:]
                return chr(body[0]), body[3:]
            _kept.extend(self.buf[:1]); self.buf = self.buf[1:]
        return None

    def push(*a, **k):
        _kept.clear()
        return _orig_push(*a, **k)

    def watch(link, seconds, echo=True):
        lines = []
        if _kept:
            for l in bytes(_kept).replace(b"\r", b"").split(b"\n"):
                if l.strip():
                    lines.append((0.0, l.decode("ascii", "replace")))
            _kept.clear()
        return lines + _orig_watch(link, seconds, echo)
    uu.Link.read_frame, uu.push, uu.watch = read_frame, push, watch

# SIGN_KEY=<key file> (signed bootloader): every image is signed for its slot and version just before it is sent, by host/sign_image.py.
if os.environ.get("SIGN_KEY"):
    import sign_image
    _plain_push, _signed = uu.push, {}

    def signed_push(link, image, version, stats, **k):
        key = (image, version)                    # the same image twice in one run keeps its signature, so a stopped update can resume
        if key not in _signed:
            _signed[key] = sign_image.sign(os.environ["SIGN_KEY"], image, version)
        return _plain_push(link, _signed[key], version, stats, **k)
    uu.push = signed_push
if __name__ == "__main__":
    script = sys.argv[1]
    sys.argv = [os.path.join(AM13, script)] + sys.argv[2:]
    runpy.run_path(sys.argv[0], run_name="__main__")
