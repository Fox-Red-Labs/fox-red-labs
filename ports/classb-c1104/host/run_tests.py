#!/usr/bin/env python3
"""Flash the self-test image, start it, read its RAM result block over SWD, three times; then a corrupted copy (one flash bit flipped
in the unused 0xFF padding after the CRC was patched), which must fail the flash CRC test.
  PROBE=<probe serial> OCD=<xPack OpenOCD folder> python3 host/run_tests.py out/classb_c1104.bin out/classb/classb_c1104.map [--logs logs]
Probe sessions are 1.5 s apart. Raw OpenOCD output goes to the log folder (serial masked)."""
import os, re, subprocess, sys, time, pathlib
img, mp = pathlib.Path(sys.argv[1]).resolve(), sys.argv[2]
logd = pathlib.Path(sys.argv[sys.argv.index("--logs") + 1] if "--logs" in sys.argv else "logs"); logd.mkdir(exist_ok=True)
probe = os.environ["PROBE"]; root = pathlib.Path(os.environ["OCD"])
addr = int(re.search(r"^([0-9a-f]{8})\s+cb_res\b", open(mp).read(), re.M).group(1), 16)
def ocd(cmds, log):
    a = [str(root/"bin"/"openocd"), "-s", str(root/"openocd"/"scripts"), "-c", "gdb port disabled", "-c", "tcl port disabled", "-c", "telnet port disabled",
         "-f", "interface/xds110.cfg", "-c", f"adapter serial {probe}", "-c", "adapter speed 2500", "-f", "target/ti_mspm0.cfg", "-c", "init"]
    for c in cmds: a += ["-c", c]
    p = subprocess.run(a + ["-c", "shutdown"], capture_output=True, text=True); t = (p.stdout + p.stderr).replace(probe, "<probe serial>").replace(str(img.parent), "<out>")
    (logd/log).write_text(t); time.sleep(1.5); return t
def block(t):
    w = {}
    for m in re.finditer(r"^0x([0-9a-f]{8}): ((?:[0-9a-f]{8} ?)+)", t, re.M):
        for i, v in enumerate(m.group(2).split()): w[int(m.group(1), 16) + 4*i] = int(v, 16)
    return [w[addr + 4*i] for i in range(16)]
def one(name, image):
    t0 = time.time(); t = ocd(["reset halt", f"program {image} verify", "reset run"], f"{name}-program.log"); tp = time.time() - t0
    ok = "Verified OK" in t; time.sleep(0.5)
    r = block(ocd([f"mdw 0x{addr:08x} 16"], f"{name}-result.log"))
    names = ["cpu.registers", "ram.march_c_transparent", "flash.crc16", "flash.crc16.sees_a_flipped_bit", "clock.mclk_against_lfclk", "stack.guard_pattern"]
    for i, n in enumerate(names, 1): print(f"  S{i} {n} {'PASS' if r[i] == 1 else 'FAIL' if r[i] == 2 else '?'}")
    print(f"{name}: verified={ok} done=0x{r[0]:08X} passes={r[11]} flow={'ok' if r[12]==1 else 'BAD'} crc computed {r[7]:04X} stored {r[8]:04X} mclk {r[9]} Hz (fcc count {r[10]}) program {tp:.2f} s")
    return r
res = [one(f"run{n}", img) for n in (1, 2, 3)]
bad = bytearray(img.read_bytes()); bad[0x1000] ^= 0x04; bp = img.parent/"classb_c1104-flipped.bin"; bp.write_bytes(bad)
r = one("flipped", bp)
good = all(x[0] == 0xC1A55B01 and x[11] == 6 for x in res); fi = r[3] == 2 and r[0] == 0xC1A55B00
print("RESULT: 3 clean runs", "PASS" if good else "FAIL", "| flipped bit caught", "PASS" if fi else "FAIL"); sys.exit(0 if good and fi else 1)
