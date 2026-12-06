#!/usr/bin/env python3
"""Size ladder: build the smallest user program (board/ladder_main.c) under each EasyLogger configuration and write out-logs/size.txt (or $LADDER_OUT).
Run from anywhere: python3 host/ladder.py. A rung whose RAM does not fit in the chip's 4 kB (stack reservation included); static = RAM without the stack reservation is linked with
64 kB of RAM only to read its size; it is never flashed. Flash and RAM come from the linker map (FLASH / SRAM 'used' columns)."""
import os, re, subprocess, sys
here = os.path.dirname(os.path.abspath(__file__)); root = os.path.join(here, "..")
os.chdir(root)
TC = os.environ.get("TC") or subprocess.run([sys.executable, os.path.join(root, "..", "..", "tools", "frl", "toolpath.py"), "ticlang", "--version", "5.1.1.LTS", "--path"], capture_output=True, text=True, check=True).stdout.strip()   # TI Arm Clang folder, found the way frl finds it
RAM = 4096
rungs = [
 # name, flags, what it is
 ("default",            "-DEL_UPSTREAM_DEFAULT",                         "upstream's elog_cfg.h values (1024 B line buffer, async ring 10240 B, buffered ring 10240 B); thread switch off"),
 ("no-async",           "-DEL_MODE_BUF",                                  "default, async mode removed (buffered ring 10240 B stays)"),
 ("direct",             "",                                               "default, no async and no buffered mode: lines go straight to the port; line buffer still 1024 B"),
 ("line-512",           "-DEL_LINE_BUF=512",                              "direct, line buffer 512 B"),
 ("line-256",           "-DEL_LINE_BUF=256",                              "direct, line buffer 256 B  (SHIPPED)"),
 ("line-128",           "-DEL_LINE_BUF=128",                              "direct, line buffer 128 B"),
 ("line-64",            "-DEL_LINE_BUF=64",                               "direct, line buffer 64 B"),
 ("s-no-assert",        "-DEL_LINE_BUF=256 -DEL_NO_ASSERT",               "shipped, ELOG_ASSERT_ENABLE off"),
 ("s-no-color",         "-DEL_LINE_BUF=256 -DEL_NO_COLOR",                "shipped, ELOG_COLOR_ENABLE off"),
 ("s-no-dir-func-line", "-DEL_LINE_BUF=256 -DEL_NO_FMT_DIR -DEL_NO_FMT_FUNC -DEL_NO_FMT_LINE", "shipped, file, function and line fields compiled out"),
 ("s-level-info",       "-DEL_LINE_BUF=256 -DEL_OUT_LVL=ELOG_LVL_INFO",   "shipped, compile-time output level INFO (debug and verbose calls vanish)"),
 ("s-small-filters",    "-DEL_LINE_BUF=256 -DEL_TAG_LEN=12 -DEL_KW_LEN=8 -DEL_TAG_LVLS=2", "shipped, tag length 12, keyword length 8, 2 per-tag levels"),
 ("s-buffered-512",     "-DEL_LINE_BUF=256 -DEL_MODE_BUF -DEL_RING=512",  "shipped, buffered output mode with a 512 B buffer"),
 ("s-async-512",        "-DEL_LINE_BUF=256 -DEL_MODE_ASYNC -DEL_RING=512","shipped, asynchronous mode (no thread; main loop drains) with a 512 B ring"),
 ("s-all-off",          "-DEL_LINE_BUF=128 -DEL_NO_ASSERT -DEL_NO_COLOR -DEL_NO_FMT_DIR -DEL_NO_FMT_FUNC -DEL_NO_FMT_LINE -DEL_OUT_LVL=ELOG_LVL_INFO -DEL_TAG_LEN=12 -DEL_KW_LEN=8 -DEL_TAG_LVLS=2", "everything above that shrinks flash or RAM, with a 128 B line"),
]
def run(name, flags, big):
    env = dict(os.environ, APP="ladder", RUNG="ladder-" + name, CFX=flags)
    if big: env["BIGRAM"] = "1"
    subprocess.run(["bash", "build.sh"], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    m = f"out/ladder-{name}/easylogger.map"
    if not os.path.exists(f"out/ladder-{name}/easylogger.out") or not os.path.exists(m): return None
    txt = open(m).read()
    fl = int(re.search(r"^\s+FLASH\s+\S+\s+\S+\s+(\S+)", txt, re.M).group(1), 16)
    sr = int(re.search(r"^\s+SRAM\s+\S+\s+\S+\s+(\S+)", txt, re.M).group(1), 16)
    sz = subprocess.run([TC + "/bin/tiarmsize", f"out/ladder-{name}/easylogger.out"], capture_output=True, text=True).stdout.split("\n")[1].split()
    return fl, sr, int(sz[1]), int(sz[2]) - 1280
out = ["EasyLogger size ladder on the LP-MSPM0L1306: smallest user program (six levels, hex dump, UART port, tick-count time stamp), TI Arm Clang 5.1.1.LTS -Os.",
       "flash = linker map FLASH used (code + constants + initialised-data image); RAM = linker map SRAM used = data + bss + the 1,280 B stack reservation (measured stack peak of logging from the main loop: 956 B; with an interrupt also logging: 1,132 B); chip has 65,528 B of usable flash and 4,096 B of RAM.",
       "A rung marked NO was linked with 64 kB of RAM to read its size; it does not link into the real 4 kB.", ""]
out.append(f"{'rung':<20} {'flash':>7} {'RAM':>7} {'static':>7}  fits  what")
for name, flags, what in rungs:
    r = run(name, flags, False)
    fits = "yes"
    if r is None or r[1] > RAM:
        r2 = run(name, flags, True)
        if r2 is None: out.append(f"{name:<20} BUILD FAILED  {what}"); continue
        if r is None or r2[1] > RAM: fits = "NO"
        r = r2
    fl, sr, d, b = r
    out.append(f"{name:<20} {fl:>7} {sr:>7} {b:>7}  {fits:<4}  {what}")
    print(out[-1]); sys.stdout.flush()
_o = os.environ.get("LADDER_OUT") or os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "out-logs", "size.txt")
os.makedirs(os.path.dirname(os.path.abspath(_o)), exist_ok=True)
open(_o, "w").write("\n".join(out) + "\n")
