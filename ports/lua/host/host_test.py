#!/usr/bin/env python3
"""Builds board/main.c and the Lua sources on this computer with host/board_host.c and runs the built-in selftest script.
  python3 host/host_test.py        ends 'LUA HOST TEST: PASS'; the second run reports a wrong clock and must fail only the clock check."""
import glob, os, re, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__)); PORT = os.path.dirname(HERE)
LUA = os.path.join(PORT, "..", "..", "third-party", "lua", "src")
LIB = "lapi lcode lctype ldebug ldo ldump lfunc lgc llex lmem lobject lopcodes lparser lstate lstring ltable ltm lundump lvm lzio lauxlib lbaselib lcorolib lmathlib lstrlib ltablib lutf8lib".split()

with tempfile.TemporaryDirectory() as d:
    scripts = os.path.join(d, "scripts.c")
    subprocess.run([sys.executable, os.path.join(PORT, "gen_scripts.py"), scripts] + [os.path.join(PORT, "scripts", s + ".lua") for s in ("hello", "selftest", "blink", "bench")], check=True)
    def build(name, flags):
        exe = os.path.join(d, name)
        subprocess.run(["cc", "-O2", "-w", "-std=gnu11", "-DLUA_COMPAT_5_3=0", "-include", os.path.join(PORT, "board", "frl_lua.h"), "-I", os.path.join(PORT, "board"), "-I", LUA] + flags +
                       [os.path.join(PORT, "board", "main.c"), os.path.join(HERE, "board_host.c"), scripts] + [os.path.join(LUA, f + ".c") for f in LIB] + ["-lm", "-o", exe], check=True)
        return exe

    def run(exe):
        r = subprocess.run([exe], input=b"board.run('selftest')\r", capture_output=True, timeout=60)
        out = r.stdout.decode("utf-8", "replace")
        m = re.search(r"SELFTEST (\d+) passed, (\d+) failed", out)
        if not m:
            sys.exit("no selftest summary:\n" + out[-800:])
        return int(m.group(1)), int(m.group(2)), [l.strip() for l in out.splitlines() if l.startswith("FAIL")]

    good = run(build("good", [])); bad = run(build("wrong_clock", ["-DFRL_REPORT_HZ=160000000"]))
    print("selftest: %d passed, %d failed %s" % good)
    print("control (reports 160 MHz, counts at 100 MHz): %d passed, %d failed %s" % bad)
    ok = good[1] == 0 and bad[1] == 1 and bad[2] == ["FAIL cpu clock"]
    print("LUA HOST TEST: " + ("PASS" if ok else "FAIL"))
    sys.exit(0 if ok else 1)
