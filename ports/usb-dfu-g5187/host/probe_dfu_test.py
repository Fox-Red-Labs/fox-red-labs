#!/usr/bin/env python3
"""Drive the bootloader's DFU callbacks from the debug probe, with no USB host tool.

  probe_dfu_test.py --probe <probe serial> --runs 3 --ports-uart <backchannel port> [--nm <tiarmnm>] [--log FILE]

This is NOT the host-side proof (that needs dfu-util, see host/dfu_proof.sh). It proves the part of the bootloader that is
this port's own code: the flash erase and program path, the CRC32 check at manifest, the image record, upload, the boot
decision and the jump. It puts the chip in DFU mode through the "stay in DFU" RAM word (what the application writes on DETACH),
halts it, copies a .dfu file into RAM and calls tud_dfu_download_cb once per 1 kB block and tud_dfu_manifest_cb at the end,
exactly as TinyUSB's DFU class would, then checks flash, record and status, resets the chip and watches the USB id and the UART.
Each run: v1, upload, v2, a corrupted v2, a truncated v2, then v2 again.
"""
import argparse, glob, os, re, struct, subprocess, sys, tempfile, time, zlib

HERE = os.path.dirname(os.path.abspath(__file__)); PORT = os.path.dirname(HERE)
OUT = os.path.join(PORT, "out"); RAM = 0x20203000; UPRAM = 0x20205000

def sh(*a, **k): return subprocess.run(list(a), capture_output=True, text=True, **k)

def symbols(nm):
    t = sh(nm, os.path.join(OUT, "boot", "boot.out")).stdout
    s = {}
    for l in t.splitlines():
        p = l.split()
        if len(p) == 3 and p[2] in ("main", "tud_dfu_download_cb", "tud_dfu_manifest_cb", "tud_dfu_upload_cb", "_dfu_ctx", "gFrlT"):
            s[p[2]] = int(p[0], 16)
    return s

class T:
    def __init__(a, probe, nm, uart, log):
        a.probe, a.uart, a.log = probe, uart, log; a.s = symbols(nm); a.fail = 0; a.n = 0
        a.tmp = tempfile.mkdtemp(prefix="frl-dfu-")
    def say(a, m):
        print(m, flush=True); a.log.write(m + "\n"); a.log.flush()
    def check(a, name, ok, detail=""):
        a.n += 1; a.fail += 0 if ok else 1
        a.say("  %-4s %s %s" % ("PASS" if ok else "FAIL", name, detail))
    def ocd(a, *cmds):
        r = sh(os.path.join(HERE, "ocd.sh"), a.probe, *cmds); return r.stdout
    def wait_pid(a, pid, lim=6.0):
        r = sh(sys.executable, os.path.join(HERE, "usbwatch.py"), "wait", "%x" % pid, str(lim)); return r.returncode == 0, r.stdout.strip()
    def pids(a):
        return sorted(int(m.group(1), 16) for m in re.finditer(r"pid 0x([0-9a-f]{4})", sh(sys.executable, os.path.join(HERE, "usbwatch.py"), "ids").stdout))
    def enter_dfu(a):
        a.ocd("halt", "mww 0x20207ff0 0xDF0B007D", "mww 0xE000ED0C 0x05FA0004")
        ok, msg = a.wait_pid(0x4011); a.check("stay-in-DFU word survives the reset, bootloader enumerates (pid 0x4011)", ok, msg); return ok
    def uart_lines(a, secs):
        r = sh(sys.executable, os.path.join(HERE, "usbwatch.py"), "uart", a.uart, str(secs)); return r.stdout
    def reboot_and_watch(a):
        # hold the serial port open across the reset (it buffers while closed), and drop what was printed before the reset
        p = subprocess.Popen([sys.executable, os.path.join(HERE, "usbwatch.py"), "uart", a.uart, "9"], stdout=subprocess.PIPE, text=True)
        time.sleep(1.2)
        a.ocd("halt", "mww 0xE000ED0C 0x05FA0004")
        time.sleep(3.0); ids = a.pids()
        out = p.communicate()[0]
        return out, ids
    def call(a, fn, r0=0, r1=0, r2=0, r3=0):
        return ["reg r0 %d" % r0, "reg r1 %d" % r1, "reg r2 %d" % r2, "reg r3 %d" % r3, "reg lr 0x%x" % (a.s["main"] | 1),
                "reg pc 0x%x" % a.s[fn], "resume", "wait_halt 8000"]
    def download(a, f, tag):
        data = open(f, "rb").read(); n = (len(data) + 1023) // 1024
        cmds = ["halt", "bp 0x%x 2 hw" % a.s["main"], "load_image %s 0x%x bin" % (f, RAM)]
        for b in range(n):
            cmds += a.call("tud_dfu_download_cb", 0, b, RAM + 1024 * b, min(1024, len(data) - 1024 * b))
        cmds += a.call("tud_dfu_manifest_cb", 0)
        d = a.s["_dfu_ctx"]; t = a.s["gFrlT"]
        cmds += ["mdb 0x%x 5" % d, "mdw 0x%x 3" % t, "dump_image %s/app.bin 0x4000 %d" % (a.tmp, len(data)), "dump_image %s/rec.bin 0x1fc00 16" % a.tmp, "rbp all"]
        out = a.ocd(*cmds)
        m = re.search(r"0x%08x: (\w\w) (\w\w) (\w\w) (\w\w) (\w\w)" % d, out)
        status = int(m.group(5), 16) if m else -1
        m = re.search(r"0x%08x: (\w{8}) (\w{8}) (\w{8})" % t, out)
        cyc = [int(x, 16) for x in m.groups()] if m else [0, 0, 0]
        flash = open(a.tmp + "/app.bin", "rb").read() if os.path.exists(a.tmp + "/app.bin") else b""
        rec = open(a.tmp + "/rec.bin", "rb").read() if os.path.exists(a.tmp + "/rec.bin") else b""
        for x in ("app.bin", "rec.bin"):
            try: os.remove(a.tmp + "/" + x)
            except OSError: pass
        return data, status, cyc, flash, rec
    def upload(a, want):
        n = (len(want) + 1023) // 1024
        cmds = ["halt", "bp 0x%x 2 hw" % a.s["main"]]
        for b in range(n + 1):
            cmds += a.call("tud_dfu_upload_cb", 0, b, UPRAM + 1024 * b, 1024) + ["reg r0"]
        cmds += ["dump_image %s/up.bin 0x%x %d" % (a.tmp, UPRAM, len(want)), "rbp all"]
        out = a.ocd(*cmds)
        rets = [int(x, 16) for x in re.findall(r"r0 \(/32\): 0x([0-9a-f]+)", out)][1::2]   # each call prints r0 twice: as set, then as returned
        got = open(a.tmp + "/up.bin", "rb").read() if os.path.exists(a.tmp + "/up.bin") else b""
        return rets, got

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--probe", required=True); ap.add_argument("--uart", required=True)
    ap.add_argument("--runs", type=int, default=3); ap.add_argument("--log", default=os.path.join(PORT, "logs", "probe-dfu-test.txt"))
    ap.add_argument("--nm", default=(glob.glob("/Applications/ti/ccs*/ccs/tools/compiler/ti-cgt-armllvm*/bin/tiarmnm") or ["tiarmnm"])[0])
    a = ap.parse_args()
    t = T(a.probe, a.nm, a.uart, open(a.log, "w"))
    dfu = os.path.join(OUT, "dfu")
    tot_fail = 0
    for run in range(1, a.runs + 1):
        t.say("run %d" % run); t.fail = 0; t.n = 0
        for name, tag, expect in (("app-v1.dfu", "v1", "ok"), ("app-v2.dfu", "v2", "ok"), ("app-v2-corrupt.dfu", "corrupt", 7), ("app-v2-trunc.dfu", "truncated", 2), ("app-v2.dfu", "v2 again", "ok")):
            f = os.path.join(dfu, name)
            if not t.enter_dfu(): continue
            data, status, cyc, flash, rec = t.download(f, tag)
            t.say(" download %s (%d bytes): status %d, last block %.2f ms, whole download %.1f ms, manifest %.2f ms" % (name, len(data), status, cyc[0] / 80e3, cyc[1] / 80e3, cyc[2] / 80e3))
            if expect == "ok":
                t.check("status OK", status == 0)
                t.check("flash equals the file", flash == data)
                crc = zlib.crc32(data[:-16]) & 0xFFFFFFFF
                t.check("record = FRLR, file length, payload CRC32", rec == struct.pack("<4sIII", b"FRLR", len(data), crc, struct.unpack("<I", data[-4:])[0]))
                if tag == "v2":                      # upload while this valid image is stored
                    pass
                lines, ids = t.reboot_and_watch()
                ver = tag[1]
                t.check("after reset: application v%s runs and prints its version line" % ver, ("app v%s start" % ver) in lines, "first output after reset: %r" % lines[:90])
                t.check("after reset: USB shows the application (pid 0x4010) and not the bootloader", 0x4010 in ids and 0x4011 not in ids, "pids %s" % ["0x%04x" % p for p in ids])
                if tag == "v1":
                    if t.enter_dfu():
                        rets, got = t.upload(data)
                        t.check("upload returns 1024-byte blocks, a short last block and then 0", all(r == 1024 for r in rets[:-2]) and 0 < rets[-2] <= 1024 and rets[-1] == 0, "returns %s" % rets)
                        t.check("uploaded bytes equal the downloaded file", got == data, "%d bytes" % len(got))
                        t.ocd("halt", "mww 0xE000ED0C 0x05FA0004")   # back to the application (record is valid)
            else:
                t.check("status is DFU error code %d" % expect, status == expect)
                t.check("image record erased (all 0xFF): the bootloader will not start this image", rec == b"\xff" * 16)
                lines, ids = t.reboot_and_watch()
                t.check("after reset: stays in the bootloader (pid 0x4011, no application pid)", 0x4011 in ids and 0x4010 not in ids, "pids %s" % ["0x%04x" % p for p in ids])
        t.say("run %d: %d of %d checks passed" % (run, t.n - t.fail, t.n)); tot_fail += t.fail
    t.say("RESULT: %s" % ("PASS" if tot_fail == 0 else "FAIL (%d)" % tot_fail)); sys.exit(1 if tot_fail else 0)

main()
