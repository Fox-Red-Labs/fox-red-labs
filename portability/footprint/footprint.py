#!/usr/bin/env python3
"""Build the smallest blink each vendor example gives and print its flash and RAM bytes.

  python3 portability/footprint/footprint.py                 every board whose tools are installed
  python3 portability/footprint/footprint.py mspm0l1306 ...  only the boards named
  python3 portability/footprint/footprint.py --list          the boards, examples and flags, no build

Each board builds TI's own example, unmodified, from a copy in a temporary folder (the SDK is never written).
The two numbers are what the linker's map file reports as used in the flash region and in the RAM regions:
the "used" column of MEMORY CONFIGURATION. The script also prints `tiarmsize` text, data and bss for the same
image, because they differ where the image carries configuration words (the CC23xx and CC27xx CCFG block).
It compares both numbers with the stored result rows in data/results/<board>.csv and prints MATCH or DIFFERS.
Nothing here touches a board: no probe, no flash, no serial port.

Tools are found the way frl finds them (tools/frl/toolfind.py and tools/frl/toolenv.py): TI's install folders,
or FRL_MSPM0_SDK, FRL_MSPM33_SDK, FRL_F3_SDK, FRL_AM13_SDK, FRL_SYSCONFIG, FRL_TICLANG. A board whose SDK or
compiler is missing prints "not built" and the reason. Builds run one at a time.
"""
import argparse
import csv
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "frl"))
import toolfind  # noqa: E402
from core import Stop  # noqa: E402

# board id: how it builds. "example" is the folder under the SDK; flash and ram name the map regions to add up.
BOARDS = {
    "mspm0l1306": dict(kind="mspm0", example="examples/nortos/LP_MSPM0L1306/driverlib/gpio_toggle_output", out="gpio_toggle_output",
                       flash=["FLASH"], ram=["SRAM"], flags="-O2 (the example's makefile)"),
    "mspm0g3507": dict(kind="mspm0", example="examples/nortos/LP_MSPM0G3507/driverlib/gpio_toggle_output", out="gpio_toggle_output",
                       flash=["FLASH"], ram=["SRAM"], flags="-O2 (the example's makefile)"),
    "mspm0g5187": dict(kind="mspm0", example="examples/nortos/LP_MSPM0G5187/driverlib/gpio_toggle_output", out="gpio_toggle_output",
                       flash=["FLASH"], ram=["SRAM"], flags="-O2 (the example's makefile)"),
    "mspm33c321a": dict(kind="mspm33", example="examples/nortos/LP_MSPM33C321A/driverlib/gpio_toggle_output", out="gpio_toggle_output",
                        flash=["FLASH"], ram=["SRAM"], flags="-O2 (the example's makefile)"),
    "cc2340r5": dict(kind="f3", example="examples/nortos/LP_EM_CC2340R5/drivers/empty", out="empty",
                     flash=["FLASH"], ram=["SRAM"], flags="-Oz (the example's makefile)"),
    "cc2755p10": dict(kind="f3", example="examples/nortos/LP_EM_CC2755P10/drivers/empty", out="empty",
                      flash=["FLASH"], ram=["SRAM"], flags="-Oz (the example's makefile)"),
    "am13e230": dict(kind="am13", example="examples/driverlib/gpio/gpio_toggle_output", out="blink",
                     flash=["FLASH_BANK0"], ram=["RAM_S", "RAM_C"], flags="-O2, SDK prebuilt libraries (see build_am13)"),
    "cc1354p10": dict(kind="f2", example="examples/nortos/LP_EM_CC1354P10_1/drivers/empty", out="empty",
                      flash=["FLASH"], ram=["SRAM"], flags="the example's makefile"),
    "f2800137": dict(kind="c2000", example="driverlib/f280013x/examples/led/led_ex1_blinky", out="led_ex1_blinky",
                     flash=[], ram=[], flags="--opt_level=off, CPU1_LAUNCHXL_FLASH configuration"),
}
ORDER = ["mspm0l1306", "mspm0g3507", "mspm0g5187", "mspm33c321a", "cc2340r5", "am13e230", "cc2755p10", "f2800137", "cc1354p10"]


class NotBuilt(Exception):
    pass


def find(kind, validated=None):
    try:
        return toolfind.find(kind, validated)
    except Stop as s:
        raise NotBuilt(s.result.text().splitlines()[0] if s.result.text() else f"{kind} not found")


def copy_tree(src, dst):
    """Copy a folder without copying permissions: the SDK folders may belong to another user and refuse chmod."""
    for d, _dirs, files in os.walk(src):
        rel = Path(d).relative_to(src)
        (Path(dst) / rel).mkdir(parents=True, exist_ok=True)
        for f in files:
            shutil.copyfile(Path(d) / f, Path(dst) / rel / f)


def run(cmd, cwd, log):
    with open(log, "w") as fh:
        p = subprocess.run(cmd, cwd=cwd, stdout=fh, stderr=subprocess.STDOUT)
    if p.returncode:
        raise NotBuilt(f"build failed (exit {p.returncode}); see {log}")


def toolenv_args(family):
    p = subprocess.run([sys.executable, str(ROOT / "tools" / "frl" / "toolenv.py"), family], capture_output=True, text=True)
    if p.returncode:
        raise NotBuilt(p.stderr.strip().splitlines()[0] if p.stderr.strip() else f"tools for {family} not found")
    return [a for a in p.stdout.split("\0") if a]


def parse_map(path):
    """The MEMORY CONFIGURATION table: region -> used bytes."""
    regions, on = {}, False
    for line in Path(path).read_text(errors="replace").splitlines():
        if "MEMORY CONFIGURATION" in line:
            on = True
            continue
        if on and line.startswith("SEGMENT ALLOCATION"):
            break
        m = re.match(r"\s+(\w+)\s+([0-9a-f]{8})\s+([0-9a-f]{8})\s+([0-9a-f]{8})\s", line) if on else None
        if m:
            regions[m.group(1)] = int(m.group(4), 16)
    return regions


def reserved(path):
    """Bytes the linker file reserves for the stack and the heap (__STACK_SIZE and __SYSMEM_SIZE symbols in the map)."""
    got = {}
    for line in Path(path).read_text(errors="replace").splitlines():
        m = re.match(r"([0-9a-f]{8})\s+(__STACK_SIZE|__SYSMEM_SIZE)\s*$", line)
        if m:
            got.setdefault(m.group(2), int(m.group(1), 16))
    return got.get("__STACK_SIZE", 0), got.get("__SYSMEM_SIZE", 0)


def size_of(cc, image):
    p = subprocess.run([str(Path(cc) / "bin" / "tiarmsize"), str(image)], capture_output=True, text=True)
    nums = p.stdout.strip().splitlines()[-1].split() if p.returncode == 0 and p.stdout.strip() else []
    return tuple(int(x) for x in nums[:3]) if len(nums) >= 3 else None


def build_make(b, work, log, sdk_kind, family, extra=None):
    sdk = find(sdk_kind)
    cc = find("ticlang", ["5.1.1.LTS"])["path"]
    ex = Path(sdk["path"]) / b["example"]
    if not ex.is_dir():
        raise NotBuilt(f"example not in this SDK: {ex}")
    dst = work / "ex"
    copy_tree(ex, dst)
    mk = dst / "ticlang"
    args = toolenv_args(family) + (extra or [])
    run(["make", "-j1"] + args, mk, log)
    return cc, mk / f"{b['out']}.out", mk / f"{b['out']}.map", sdk


def build_mspm0(b, work, log):
    return build_make(b, work, log, "mspm0_sdk", "mspm0")


def build_mspm33(b, work, log):
    sysc = find("sysconfig")
    return build_make(b, work, log, "mspm33_sdk", "mspm33-cc", [f"SYSCONFIG_TOOL={sysc['path']}"])


def build_f3(b, work, log, sdk_kind="f3_sdk", var="SIMPLELINK_LOWPOWER_F3_SDK_INSTALL_DIR"):
    sdk = find(sdk_kind)
    sysc = find("sysconfig")
    cc = find("ticlang", ["5.1.1.LTS"])["path"]
    ex = Path(sdk["path"]) / b["example"]
    if not ex.is_dir():
        raise NotBuilt(f"example not in this SDK: {ex}")
    copy_tree(ex, work / "ex")
    mk = work / "ex" / "ticlang"
    run(["make", "-j1", f"{var}={sdk['path']}", f"SYSCONFIG_TOOL={sysc['path']}", f"TICLANG_ARMCOMPILER={cc}"], mk, log)
    return cc, mk / f"{b['out']}.out", mk / f"{b['out']}.map", sdk


def build_f2(b, work, log):
    return build_f3(b, work, log, "f2_sdk", "SIMPLELINK_CC13XX_CC26XX_SDK_INSTALL_DIR")


def build_am13(b, work, log):
    """TI's gpio_toggle_output for the LP-AM13E230, built with the SDK's prebuilt libraries (no CMake)."""
    sdk = Path(find("am13_sdk")["path"])
    sysc = Path(find("sysconfig")["path"]).parent
    cc = find("ticlang", ["5.1.1.LTS"])["path"]
    ex = sdk / b["example"]
    syscfg = ex / "am13e230x_lp" / "m33_nortos" / "example.syscfg"
    gen, obj = work / "gen", work / "obj"
    gen.mkdir(); obj.mkdir()
    node, cli = sysc / "nodejs" / "node", sysc / "dist" / "cli.js"
    run([str(node), str(cli), "--product", str(sdk / ".metadata" / "product.json"), "--quiet", "--treatWarningsAsErrors",
         "--output", str(gen), str(syscfg)], work, log)
    arch = "-mcpu=cortex-m33 -march=armv8.1-m.main+cdecp0 -mthumb -mfpu=fpv5-sp-d16 -mfloat-abi=hard".split()
    s = str(sdk)
    inc = [f"-I{s}/source/compiler/m33_ti_arm_clang", f"-I{s}/source/device/am13e230x/include", f"-I{s}/source/device/am13e230x/include/hw",
           f"-I{s}/ti_sdk_config/am13e230x/default/device_support/include", f"-I{s}/source/arch/include", f"-I{s}/source/arch/m33/include",
           f"-I{s}/ti_sdk_config/am13e230x/default/arch_cfg", f"-I{s}/ti_sdk_config/am13e230x/default/arch_cfg/m33",
           f"-I{s}/source/cmsis/Core/Include", f"-I{s}/source/driverlib/am13e230x", f"-I{s}/source/utils/log/include",
           f"-I{s}/ti_sdk_config/am13e230x/default/utils_cfg", f"-I{s}/source", f"-I{gen}", f"-I{s}/examples/empty/am13e230x_lp"]
    clang = str(Path(cc) / "bin" / "tiarmclang")
    objs = []
    for src in [ex / "main.c"] + sorted(gen.glob("*.c")):
        o = obj / (src.stem + ".o")
        run([clang, "-O2"] + arch + ["-g", "-Wall"] + inc + ["-c", str(src), "-o", str(o)], work, log + "." + src.stem)
        objs.append(str(o))
    libs = [f"-Wl,-i{s}/build/am13e230x/lib/Release"] + [f"-l{n}" for n in (
        "libti_sdk_cfg_default_m33_ti_arm_clang.a", "libarch_ti_sdk_cfg_default_m33_ti_arm_clang.a",
        "libdriverlib_ti_sdk_cfg_default_m33_ti_arm_clang.a", "libutils_nortos_ti_sdk_cfg_default_m33_ti_arm_clang.a",
        "libam13e230x_m33_ti_arm_clang.a")]
    out, mp = work / "blink.out", work / "blink.map"
    run([clang] + arch + objs + libs + [f"{s}/ti_sdk_config/am13e230x/default/linker_m33_ti_arm_clang.cmd", "-Wl,--rom_model",
         "-Wl,--reread_libs", "-Wl,--diag_suppress=10063", f"-Wl,-m,{mp}", f"-L{cc}/lib", "-llibc.a", "-o", str(out)], work, log + ".link")
    return cc, out, mp, {"path": s}


def build_c2000(b, work, log):
    raise NotBuilt("the C2000 route builds through c2000-launchpad/sweep/tools/sweep_build.py, which this copy does not carry")


BUILDERS = {"mspm0": build_mspm0, "mspm33": build_mspm33, "f3": build_f3, "f2": build_f2, "am13": build_am13, "c2000": build_c2000}


def stored(board):
    f = ROOT / "data" / "results" / f"{board}.csv"
    got = {}
    if f.exists():
        for r in csv.DictReader(open(f, encoding="utf-8")):
            if r["variant"] == "bare" and r["status"] == "measured" and r["test"] in ("blink_flash_bytes", "blink_ram_bytes"):
                got[r["test"]] = int(r["value"])
    return got.get("blink_flash_bytes"), got.get("blink_ram_bytes")


def commit():
    p = subprocess.run(["git", "-C", str(ROOT), "rev-parse", "--short=9", "HEAD"], capture_output=True, text=True)
    if p.returncode == 0 and p.stdout.strip():
        return p.stdout.strip()
    f = ROOT / ".export-source"
    if f.exists():
        for line in f.read_text().splitlines():
            if line.startswith("ref="):
                return line[4:13] + " (export)"
    return "unknown"


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("boards", nargs="*")
    ap.add_argument("--list", action="store_true")
    ap.add_argument("--work", help="folder for the build copies (default: a new temporary folder, removed at the end)")
    ap.add_argument("--json", action="store_true")
    a = ap.parse_args()
    names = a.boards or ORDER
    bad = [n for n in names if n not in BOARDS]
    if bad:
        print("unknown board:", ", ".join(bad), "| known:", ", ".join(ORDER))
        return 2
    if a.list:
        for n in names:
            b = BOARDS[n]
            print(f"{n}: {b['example']}  ({b['flags']})")
        return 0
    print(f"footprint of a blink, copy at commit {commit()}")
    keep = Path(a.work) if a.work else None
    top = keep or Path(tempfile.mkdtemp(prefix="footprint-"))
    top.mkdir(parents=True, exist_ok=True)
    rows, differs = [], 0
    for n in names:
        b = BOARDS[n]
        work = top / n
        work.mkdir(exist_ok=True)
        t0 = time.time()
        try:
            cc, out, mp, sdk = BUILDERS[b["kind"]](b, work, str(work / "build.log"))
            used = parse_map(mp)
            flash = sum(used.get(r, 0) for r in b["flash"])
            ram = sum(used.get(r, 0) for r in b["ram"])
            sz = size_of(cc, out)
            stack, heap = reserved(mp)
            sf, sr = stored(n)
            ok = (flash == sf and ram == sr)
            differs += 0 if ok else 1
            row = dict(board=n, example=b["example"], compiler=Path(cc).name, sdk=Path(sdk["path"]).name, flags=b["flags"],
                       flash=flash, ram=ram, size_text_data_bss=sz, stack_reserved=stack, heap_reserved=heap, stored_flash=sf, stored_ram=sr, match=ok, seconds=round(time.time() - t0, 1))
            print(f"{n}: flash {flash} B, RAM {ram} B (tiarmsize text/data/bss {sz}; stack {stack} B and heap {heap} B reserved inside the RAM figure); stored row {sf} / {sr}: {'MATCH' if ok else 'DIFFERS'}")
        except NotBuilt as e:
            sf, sr = stored(n)
            row = dict(board=n, example=b["example"], built=False, reason=str(e), stored_flash=sf, stored_ram=sr)
            print(f"{n}: not built: {e}  (stored row {sf} / {sr})")
        rows.append(row)
    if a.json:
        print(json.dumps(rows, indent=1))
    if not keep:
        shutil.rmtree(top, ignore_errors=True)
    return 1 if differs else 0


if __name__ == "__main__":
    sys.exit(main())
