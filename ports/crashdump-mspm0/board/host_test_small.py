#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-3-Clause
"""Host test of the small build: compile the kit's host helper with CRASHDUMP_STACK_WORDS=W and CRASHDUMP_CRASH_STACK_BYTES=C, check the
record length, the decoder (unchanged), the CRC against zlib, the lifecycle, the bounds and keep-first behaviour. python3 host_test_small.py [W] [C]"""
import os, subprocess, sys, tempfile, zlib, struct
HERE = os.path.dirname(os.path.abspath(__file__)); H = os.path.join(HERE, "..", "host"); K = os.path.join(HERE, "..", "crashdump")
sys.path.insert(0, H)
import crashdump_decode as cd
W = int(sys.argv[1]) if len(sys.argv) > 1 else 8; C = int(sys.argv[2]) if len(sys.argv) > 2 else 160
exe = os.path.join(tempfile.mkdtemp(), "hr")
subprocess.check_call(["cc", "-std=c11", "-Wall", "-DCRASHDUMP_HOST_TEST", "-DCRASHDUMP_STACK_WORDS=%d" % W, "-DCRASHDUMP_CRASH_STACK_BYTES=%d" % C,
                       "-I" + K, os.path.join(H, "host_record.c"), "-o", exe])
fail = 0
def check(name, ok):
    global fail
    print(("PASS " if ok else "FAIL ") + name); fail += not ok
for mode in ("frame", "noframe"):
    line = subprocess.run([exe, mode], capture_output=True, text=True).stdout
    w = cd.parse_line(line); r = cd.parse_record(w)
    check("%s: %d words (expected %d), CRC good, equals zlib" % (mode, len(w), cd.STACK0 + W + 1),
          len(w) == cd.STACK0 + W + 1 and r["crc_ok"] and r["crc"] == zlib.crc32(b"".join(struct.pack("<I", x) for x in w[:-1])) & 0xFFFFFFFF)
    check("%s: record format version 2 (build id word checked against the ELF)" % mode, r["version"] == 2 == cd.VERSION)
    check("%s: %d stack words decoded" % (mode, len(r["stack"])), len(r["stack"]) == (W if mode == "frame" else 0))
for mode, n in (("lifecycle", 4), ("bounds", 4), ("keepfirst", 3)):
    o = subprocess.run([exe, mode], capture_output=True, text=True)
    check("%s: %d of %d" % (mode, o.stdout.count("PASS"), n), o.returncode == 0 and o.stdout.count("PASS") == n)
print("small build W=%d C=%d: %s" % (W, C, "OK" if not fail else "FAILED")); sys.exit(1 if fail else 0)
