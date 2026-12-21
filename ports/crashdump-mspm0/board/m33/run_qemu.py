#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-3-Clause
"""Fault the Cortex-M33 example in QEMU (mps2-an505), every fault kind, and check each record against the ELF.
  python3 board/m33/run_qemu.py <crashdump.out> [--runs 3] [--wrong-elf OTHER.out] [--log FILE]
The same checks on a board that already holds the image: add --port /dev/cu.usbmodem...1 (115200 baud). It writes nothing to the board.
Passes when each record has a good CRC, the right reason bit, and names the function and line (from pc, lr or the stack words). Exit 0 = all passed."""
import argparse, os, re, selectors, subprocess, sys, time
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "host"))
import crashdump_decode as cd

# command: (function, CFSR bit name or None, where the name must come from, flags that must be set)
EXPECT = {"1": ("fault_null_call", "INVSTATE", "lr", []), "2": ("fault_unaligned", "UNALIGNED", "pc", []), "3": ("fault_undefined", "UNDEFINSTR", "pc", []),
          "4": ("fault_recurse", "STKOF", "any", ["SP_BELOW"]), "5": ("crashdump_soft_fault", "UNDEFINSTR", "pc", []), "6": ("fault_divide", "DIVBYZERO", "pc", []),
          "7": ("fault_bus", "PRECISERR", "pc", []), "8": ("fault_fpu", "UNDEFINSTR", "pc", ["FP_FRAME"]), "9": ("fault_undefined", "UNDEFINSTR", "pc", ["USED_PSP"]),
          "a": ("fault_recurse", "STKOF", "any", ["SP_BELOW", "USED_PSP"]), "b": ("fault_big_local", "STKOF", "pc", ["SP_BELOW", "FRAME_OK"]), "n": ("main", None, "pc", [])}


class Qemu:
    def __init__(self, elf):
        self.p = subprocess.Popen(["qemu-system-arm", "-M", "mps2-an505", "-nographic", "-monitor", "none", "-serial", "stdio", "-kernel", elf],
                                  stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, bufsize=0)
        self.sel = selectors.DefaultSelector(); self.sel.register(self.p.stdout, selectors.EVENT_READ); self.buf = b""

    def wait(self, pat, secs=8):
        end = time.monotonic() + secs
        while time.monotonic() < end:
            if re.search(pat, self.buf):
                return True
            if self.sel.select(0.1):
                d = os.read(self.p.stdout.fileno(), 4096)
                if not d:
                    return False
                self.buf += d
        return False

    def close(self):
        self.p.kill(); self.p.wait()


class Board:
    """The same interface over a serial port, opened once and held open. A new run needs no reset: each fault ends in one."""
    def __init__(self, port):
        import fcntl, struct, termios
        self.fd = os.open(port, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK); t = termios.tcgetattr(self.fd)
        t[0] = t[1] = t[3] = 0; t[2] = termios.CS8 | termios.CREAD | termios.CLOCAL; termios.tcsetattr(self.fd, termios.TCSANOW, t)
        fcntl.ioctl(self.fd, 0x80045402, struct.pack("i", 115200)); self.buf = b""; self.p = self; self.stdin = self   # 0x80045402: macOS IOSSIOSPEED
        time.sleep(0.3); self.write(b"?")

    def write(self, b):
        os.write(self.fd, b)

    def wait(self, pat, secs=8):
        end = time.monotonic() + secs
        while time.monotonic() < end:
            if re.search(pat, self.buf):
                return True
            try:
                self.buf += os.read(self.fd, 4096)
            except BlockingIOError:
                time.sleep(0.01)
        return False

    def close(self):
        os.close(self.fd)


def main():
    ap = argparse.ArgumentParser(); ap.add_argument("elf"); ap.add_argument("--runs", type=int, default=3); ap.add_argument("--wrong-elf"); ap.add_argument("--log"); ap.add_argument("--port")
    ap.add_argument("--only", help="fault letters to run, default all"); ap.add_argument("--bad-address", type=lambda v: int(v, 0), default=0x60000000)
    a = ap.parse_args(); out = open(a.log, "w") if a.log else None; ok = total = refused = 0

    def say(s):
        print(s)
        if out:
            out.write(s + "\n")
    lines = {m.group(1): i for i, l in enumerate(open(os.path.join(HERE, "faults.c")), 1) for m in [re.search(r"FAULT_LINE_(\w)", l)] if m}
    lines["9"] = lines["3"]; lines["a"] = lines["4"]
    objdump = subprocess.run([sys.executable, os.path.join(HERE, "../../../../tools/frl/toolpath.py"), "ticlang", "--path"], capture_output=True, text=True).stdout.strip() + "/bin/tiarmobjdump"
    start = (lambda: Board(a.port)) if a.port else (lambda: Qemu(a.elf))
    for run in range(1, a.runs + 1):
        q = start()
        try:
            if not q.wait(rb"READY|STATE"):
                say("no READY: %r" % q.buf[-300:]); return 1
            for c, (fn, bit, src, flags) in EXPECT.items():
                if a.only and c not in a.only: continue
                total += 1; q.buf = b""; q.p.stdin.write(c.encode()); bad = []
                if not q.wait(rb"CD1:[0-9a-f]+\r?\n[^\n]*\n[^\n]*READY"):
                    say("run %d fault %s FAIL no record: %r" % (run, c, q.buf[-200:])); q.close(); q = start(); q.wait(rb"READY|STATE"); continue
                text = q.buf.decode("latin1"); d = cd.decode(text, a.elf, objdump=objdump); r = d["record"]
                bits = [n for b, n, _ in cd.CFSR if r["cfsr"] & (1 << b)]
                if not r["crc_ok"]: bad.append("CRC")
                if bit and bit not in bits: bad.append("reason %s" % bits)
                for f in flags:
                    if f not in d["flags"]: bad.append("flag %s missing" % f)
                hits = [b for b in d["backtrace"] if b["function"] == fn and (src == "any" or b["src"] == src)]
                if not hits: bad.append("%s not named: %s" % (fn, [(b["src"], b["function"]) for b in d["backtrace"]][:6]))
                if c in lines and not any((b.get("line") or "").endswith("faults.c:%d" % lines[c]) for b in hits): bad.append("line %s, wanted %d" % ([b.get("line") for b in hits][:2], lines[c]))
                size = r["fault_sp"] - r["psp" if "USED_PSP" in d["flags"] else "msp"]
                want = 0 if "NOT_PUSHED" in d["flags"] else (104 if c == "8" else 32) + 4 * (r["xpsr"] >> 9 & 1)
                if size != want: bad.append("frame %d bytes, wanted %d" % (size, want))
                if c in "4a" and "NOT_PUSHED" not in d["flags"] and (d["pc"] or {}).get("function") != fn: bad.append("a frame that was never pushed was read")
                if c == "9" and "SP_BELOW" in d["flags"]: bad.append("called a stack overflow")
                if c == "n" and r["kind"] != 2: bad.append("kind %d" % r["kind"])
                if c == "7" and r["bfar"] != a.bad_address: bad.append("bfar 0x%x" % r["bfar"])
                if a.wrong_elf:
                    try:
                        cd.decode(text, a.wrong_elf); bad.append("wrong ELF accepted")
                    except cd.BuildIdError as e:
                        refused += e.code == 3
                ok += not bad
                say("run %d fault %s %s %s from %s, %s, flags %s, %s" % (run, c, "PASS" if not bad else "FAIL " + "; ".join(bad), fn, "/".join(sorted({b["src"].split("[")[0] for b in hits})),
                    "+".join(bits) or "no reason bits", ",".join(d["flags"]), re.search(r"CYC.*", text).group(0).strip()))
                if out: out.write(text.strip() + "\n")
        finally:
            q.close()
    say("RESULT %s: %d of %d" % ("PASS" if ok == total else "FAIL", ok, total) + (", wrong ELF refused %d of %d" % (refused, total) if a.wrong_elf else ""))
    return 0 if ok == total else 1


sys.exit(main())
