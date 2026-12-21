#!/usr/bin/env python3
"""Load a RAM image into the LP-MSPM33C321A with TI's OpenOCD, start it and keep what it prints. Nothing is written to flash.
  python3 host/ram_run.py run <probe serial> <image.out> <log file> <end text>     load, run, log until a line holds <end text> and IDLE follows
  python3 host/ram_run.py flash-hash <probe serial>                                 read the 1 MB main flash and print its SHA-256 (reads only)
Needs pyserial and TI's OpenOCD (tools/frl/toolpath.py ti_openocd finds it). The serial port is opened before the load, so no line is missed.
An image with one byte outside the 256 kB RAM is refused before the probe is touched."""
import hashlib, os, struct, subprocess, sys, tempfile, threading, time
HERE = os.path.dirname(os.path.abspath(__file__)); REPO = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
RAM, RAM_END, FLASH, FLASH_LEN = 0x30000000, 0x30040000, 0x10000000, 0x100000

def openocd(probe, op, cmds):
    exe = subprocess.run([sys.executable, os.path.join(REPO, "tools/frl/toolpath.py"), "ti_openocd"], capture_output=True, text=True).stdout.strip()
    if not exe: sys.exit("TI's OpenOCD not found: see tools/frl/toolpath.py ti_openocd")
    a = [sys.executable, os.path.join(REPO, "tools/frl/lock.py"), "exec", "--serial", probe, "--op", op, "--", exe,
         "-c", "gdb_port disabled; tcl_port disabled; telnet_port disabled", "-f", "interface/xds110.cfg", "-c", "adapter serial " + probe,
         "-f", "target/ti_mspm33.cfg", "-c", "mspm33.cpu configure -work-area-size 0"]   # no work area: OpenOCD would put it on top of the image
    for c in ["init", *cmds, "shutdown"]: a += ["-c", c]
    r = subprocess.run(a, capture_output=True, text=True, timeout=300)
    return r.returncode, (r.stdout + r.stderr).replace(probe, "<probe serial>")

def segments(path):
    b = open(path, "rb").read()
    assert b[:6] == b"\x7fELF\x01\x01", "not a 32-bit little-endian ELF file"
    entry, phoff = struct.unpack_from("<II", b, 24); phsize, phnum = struct.unpack_from("<HH", b, 42)
    out = []
    for i in range(phnum):
        t, off, va, pa, fs, ms, fl, al = struct.unpack_from("<8I", b, phoff + i * phsize)
        if t == 1 and fs: out.append((pa, fs))
        if t == 1 and not (RAM <= pa and pa + max(fs, ms) <= RAM_END): sys.exit("refused: the image has a part at 0x%08x, outside RAM" % pa)
    if not out or not RAM <= entry < RAM_END: sys.exit("refused: nothing to load, or the entry point 0x%08x is outside RAM" % entry)
    return entry, out

def run(probe, image, log, endtext):
    import serial
    entry, segs = segments(image)
    s = serial.Serial("/dev/cu.usbmodem%s1" % probe, 115200, timeout=0.05); s.reset_input_buffer()
    res, img = {}, os.path.abspath(image)
    t = threading.Thread(target=lambda: res.update(r=openocd(probe, "RAM run", ["reset halt", "load_image {%s} 0 elf" % img, "verify_image {%s} 0 elf" % img, "reg pc 0x%08x" % (entry & ~1), "resume"])))
    t.start(); buf, end = b"", time.monotonic() + 240
    while time.monotonic() < end:
        buf += s.read(4096)
        i = buf.find(endtext.encode())
        if i >= 0 and b"IDLE" in buf[i:]: break
        if not t.is_alive() and res["r"][0] != 0: break
    t.join(); s.close(); rc, out = res["r"]
    i = buf.find(endtext.encode())
    if rc != 0 or i < 0:
        print("no result; OpenOCD exit %s:\n%s\nserial: %r" % (rc, out[-1800:], buf[-300:])); return 2
    j = buf.rfind(b"LP-MSPM33C321A", 0, i); j = buf.rfind(b"\n", 0, j) + 1       # the image's banner line; before it is what the program in flash printed
    text = buf[j:buf.index(b"IDLE", i)].decode("latin1").replace("\r", "")
    open(log, "w").write("# RAM image, %d bytes loaded at 0x%08x, read back equal; nothing written to flash\n" % (sum(n for _, n in segs), segs[0][0]) + text)
    last = [l for l in text.splitlines() if endtext in l][-1]; print(last)
    return 0 if "PASS" in last else 1

def flash_hash(probe):
    with tempfile.TemporaryDirectory() as d:
        f = os.path.join(d, "flash.bin")
        rc, out = openocd(probe, "flash read", ["reset halt", "dump_image {%s} 0x%08x 0x%x" % (f, FLASH, FLASH_LEN), "reset run"])
        if rc or not os.path.exists(f) or os.path.getsize(f) != FLASH_LEN: print(out[-1500:]); return 2
        print("main flash, %d bytes, sha256 %s" % (FLASH_LEN, hashlib.sha256(open(f, "rb").read()).hexdigest())); return 0

if __name__ == "__main__":
    a = sys.argv[1:]
    if len(a) == 5 and a[0] == "run": sys.exit(run(*a[1:]))
    if len(a) == 2 and a[0] == "flash-hash": sys.exit(flash_hash(a[1]))
    sys.exit(__doc__)
