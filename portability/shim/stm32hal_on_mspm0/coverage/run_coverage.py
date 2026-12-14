#!/usr/bin/env python3
"""Coverage harness for the STM32 HAL layer: compiles real ST-HAL source files unchanged against the layer
and ranks what is missing.

  python3 run_coverage.py --corpus <dir> --out <scratch dir> --report <report.md> [--json <file.json>] [--jobs 4]

Corpus layout (see CORPUS.md): <corpus>/STM32CubeG0, <corpus>/STM32CubeF4 (sparse: Projects/<board>) and
<corpus>/libs/Fox-Red-Labs_<repo>. Each source file is compiled on its own with TI Arm Clang to an object, the layer
force-included the way build.sh does it, and the project's own include folders on the path. Nothing from the corpus
is copied into the repository. Per file the harness records: compiles or not, and every error normalized to an
ST symbol (undeclared identifier, unknown type, missing header, missing struct field). Then every object is checked
for HAL_/LL_/BSP_ symbols that are called but defined nowhere (declared in the header, not implemented).

Other chips: `--target <id>` for any id in targets.json (the MSPM0 devices, MSPM33, SimpleLink F2/F3 with names only, the AM243x layer);
see FAMILIES.md, families.py (reports), gen_adapt.py (stand-ins for blocks a chip lacks) and stubscan.py (bodies that do not work).
`--target mspm0` is the original command line and is unchanged.
"""
import argparse, collections, hashlib, concurrent.futures as cf, glob, json, os, re, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
import fwd_headers
LAYER = os.path.dirname(HERE)
REPO = os.path.abspath(os.path.join(LAYER, "..", "..", ".."))

TARGETS_JSON = os.path.join(HERE, "targets.json")
def json_targets():
    try: return json.load(open(TARGETS_JSON))["targets"]
    except OSError: return {}
JT = json_targets()

def tool_path(kind):
    if kind == "am243_sdk":      # not one of toolpath.py's kinds: found the way the AM243x build.sh finds it
        for root in (os.environ.get("FRL_AM243_SDK"), os.path.join(os.environ.get("FRL_TI_ROOT", ""), "mcu_plus_sdk_am243x_12_01_00_33"),
                     os.path.expanduser("~/ti/mcu_plus_sdk_am243x_12_01_00_33"), "/Applications/ti/mcu_plus_sdk_am243x_12_01_00_33"):
            if root and os.path.isdir(root): return root
        raise SystemExit("MCU+ SDK for AM243x not found: set FRL_AM243_SDK")
    tp = os.path.join(REPO, "tools", "frl", "toolpath.py")
    return subprocess.run([sys.executable, tp, kind, "--path"], capture_output=True, text=True, check=True).stdout.strip()

def tool_paths():
    out = subprocess.run(["bash", "-c", f". {REPO}/tools/frl/toolpaths.sh && echo $SDK && echo $CC"], capture_output=True, text=True).stdout.split("\n")
    return out[0], out[1]

def am13_tool_paths():
    tp = os.path.join(REPO, "tools", "frl", "toolpath.py")
    q = lambda k: subprocess.run([sys.executable, tp, k, "--path"], capture_output=True, text=True, check=True).stdout.strip()
    return os.environ.get("FR_AM13_SDK") or q("am13_sdk"), q("ticlang")     # FR_AM13_SDK: measure another SDK folder (the default is the one toolpath.py finds)

def make_target(name, sdk):
    """The compile and link settings of one target. 'mspm0' (the default) is the command line this harness always used."""
    if name == "mspm0":
        return {"arch": ["-mcpu=cortex-m0plus", "-march=thumbv6m", "-mfloat-abi=soft", "-mthumb"],
                "defs": ["-D__MSPM0G3507__", "-D__USE_SYSCONFIG__"], "force": ["-include", os.path.join(LAYER, "stm32_hal_mspm0.h")],
                "incs": [os.path.join(LAYER, "include"), LAYER, sdk + "/source/third_party/CMSIS/Core/Include", sdk + "/source"],
                "fwd_body": None, "fwd_have": None, "main_h": '#include "stm32f4xx_hal.h"\n', "libs": None}
    if name == "am13e230":
        h = sdk + "/source/compatibility/stm32g4_hal/STM32G4xx_HAL_Driver/Inc"
        umbrella = "".join(f'#include "stm32g4xx_hal{m}.h"\n' for m in ("", "_gpio", "_dma", "_uart", "_spi"))   # what ST's stm32g4xx_hal.h pulls in through its conf header, for the five modules the layer has
        cfg = sdk + "/ti_sdk_config/am13e230x/default"
        rel = sdk + "/build/am13e230x/lib/Release/"
        return {"arch": ["-mcpu=cortex-m33", "-march=armv8.1-m.main+cdecp0", "-mthumb", "-mfpu=fpv5-sp-d16", "-mfloat-abi=hard"],
                "defs": [], "force": [],
                "incs": [h, sdk + "/source/compiler/m33_ti_arm_clang", sdk + "/source/device/am13e230x/include", sdk + "/source/device/am13e230x/include/hw",
                         cfg + "/device_support/include", sdk + "/source/arch/include", sdk + "/source/arch/m33/include", cfg + "/arch_cfg", cfg + "/arch_cfg/m33",
                         sdk + "/source/cmsis/Core/Include", sdk + "/source/driverlib/am13e230x", sdk + "/source/utils/log/include", cfg + "/utils_cfg",
                         sdk + "/source/hal/am13e230x/include", cfg + "/Hal_Cfg", sdk + "/source"],     # the include list of am13e230/stm32g4-hal/build.sh
                "fwd_body": "/* forwards an ST header name to the layer's headers */\n" + umbrella, "fwd_have": h, "main_h": umbrella,
                "libs": [rel + "lib%s_ti_sdk_cfg_default_m33_ti_arm_clang.a" % n for n in ("stm32g4_hal", "hal", "arch", "driverlib", "utils_nortos")] + [rel + "libam13e230x_m33_ti_arm_clang.a"]}
    if name == "am13e230-compat":
        # the SDK's layer plus the companion in am13e230/stm32g4-hal/compat: its header is force-included, its sources are compiled for the link check
        t = make_target("am13e230", sdk)
        comp = os.path.join(REPO, "am13e230", "stm32g4-hal", "compat")
        t["force"] = ["-include", os.path.join(comp, "st_am13_compat.h")]
        t["incs"] = [comp, LAYER] + t["incs"]
        t["fwd_body"] = "/* forwards an ST header name to the layer's headers and the companion */\n" + t["main_h"] + '#include "st_am13_compat.h"\n'
        t["main_h"] = '#include "st_am13_compat.h"\n'
        skip = [x for x in os.environ.get("FR_COMPAT_SKIP", "").split(",") if x]   # file names of the companion to leave out (to measure it in steps)
        t["compat_srcs"] = [f for f in sorted(glob.glob(os.path.join(comp, "*.c"))) if os.path.basename(f) not in skip]
        return t
    if name in JT and JT[name]["layer"] in ("names", "am243x"):
        t = JT[name]
        defs = ["-D" + t["device_define"]] + ["-D" + d for d in t.get("extra_defs", [])]
        sdk_inc = [os.path.join(sdk, p) for p in t.get("sdk_includes", [])]
        if t["layer"] == "names":
            ad = os.path.join(HERE, "adapt", "names-only"); inc = os.path.join(ad, "inc"); os.makedirs(inc, exist_ok=True)
            for h in sorted(os.listdir(os.path.join(LAYER, "include"))):
                if h.endswith(".h") and not h.startswith("_"): open(os.path.join(inc, h), "w").write("/* names only: the measure for a family with no HAL layer; see ../fr_names_only.h */\n")
            open(os.path.join(inc, "_ansi.h"), "w").write(open(os.path.join(LAYER, "include", "_ansi.h")).read())    # a libc header some ST libraries include
            ty = "".join(open(os.path.join(LAYER, h)).read() for h in ("stm32_hal_types.h", "stm32_hal_names.h", "stm32_ll_names.h"))      # the peripheral register types ST's handles point to: opaque here (the layer's own header defines them per chip)
            opq = sorted(set(re.findall(r"\b([A-Z][A-Za-z0-9_]*(?:_TypeDef|InitTypeDef))\b", ty)) - set(re.findall(r"\}\s*([A-Za-z0-9_]+(?:_TypeDef|InitTypeDef))\s*;", ty)))
            open(os.path.join(ad, "fr_names_only_types.h"), "w").write("/* opaque register-block types, written by run_coverage.py */\n#include <stdint.h>\n" + "".join("typedef struct { uint32_t fr_opaque; } %s;\n" % n for n in opq))
            return {"arch": t["arch"], "defs": defs, "force": ["-include", os.path.join(ad, "fr_names_only_types.h"), "-include", os.path.join(ad, "fr_names_only.h")], "incs": [inc, LAYER] + sdk_inc,
                    "fwd_body": "/* names only */\n", "fwd_have": None, "fwd_have_dir": inc, "main_h": '#include "stm32f4xx_hal.h"\n', "libs": None,
                    "shim_arch": t["arch"], "shim_defs": defs, "shim_force": [], "shim_incs": [], "layer_dir": None, "scan": True, "driverlib": None, "desc": t}
        ld = os.path.join(REPO, t["layer_dir"])      # the AM243x layer (a held folder: read only)
        return {"arch": t["arch"], "defs": defs, "force": ["-include", os.path.join(ld, t["layer_header"])], "incs": [os.path.join(ld, "include"), ld] + sdk_inc,
                "fwd_body": '/* forwards an ST header name to the AM243x layer */\n#include "%s"\n' % t["layer_header"], "fwd_have": None, "fwd_have_dir": os.path.join(ld, "include"),
                "main_h": '#include "stm32f4xx_hal.h"\n', "libs": None, "shim_arch": t["arch"], "shim_defs": defs, "shim_force": [], "shim_incs": [ld] + sdk_inc,
                "layer_dir": ld, "scan": True, "driverlib": None, "desc": t}
    if name in JT:
        t = JT[name]
        ad = os.path.join(HERE, "adapt", name)
        force = [x for h in (os.path.join(ad, "fr_adapt.h"),) if os.path.exists(h) for x in ("-include", h)]
        defs = ["-D" + t["device_define"]] + ["-D" + d for d in t.get("extra_defs", []) + t.get("layer_defs", [])]    # layer_defs: switches of the layer this chip needs (M33: the layer's UNICOMM path)
        shim_inc = [os.path.join(ad, "inc")] if os.path.isdir(os.path.join(ad, "inc")) else []     # a header the SDK lacks on this core, forwarded (adapt/<target>/inc)
        core_inc = sdk + "/source/third_party/CMSIS/Core/Include"
        return {"arch": t["arch"], "defs": defs, "force": force + ["-include", os.path.join(LAYER, "stm32_hal_mspm0.h")],
                "incs": shim_inc + [os.path.join(LAYER, "include"), LAYER, core_inc, sdk + "/source"],
                "fwd_body": None, "fwd_have": None, "main_h": '#include "stm32f4xx_hal.h"\n', "libs": None,
                "shim_arch": t["arch"], "shim_defs": defs, "shim_force": force, "shim_incs": shim_inc + [LAYER, core_inc, sdk + "/source"],
                "scan": True, "driverlib": os.path.join(sdk, t["driverlib"]) if t.get("driverlib") else None, "desc": t}
    raise SystemExit("unknown --target " + name)

SKIP_DIRS = {"test", "tests", "drivers", "cmsis", "middlewares", "lwrb", "lwip", "usb_device", "usbd", ".git", "mdk-arm", "ewarm", "stm32cubeide", "debug", "release", "build", "utilities", "fatfs", "freertos", "third_party", "stm32f1xx_hal_driver", "stm32f4xx_hal_driver", "stm32l4xx_hal_driver"}   # compared in lower case: ST's own HAL library and vendored middleware are not the corpus
SKIP_FILES = re.compile(r"^(system_stm32|startup_|syscalls|sysmem)")   # clock set-up, start-up, newlib stubs
ARCH = ["-mcpu=cortex-m0plus", "-march=thumbv6m", "-mfloat-abi=soft", "-mthumb"]   # the MSPM0 default; see make_target
T = None   # the active target's settings, set in main()

def families(path):
    p = path
    if "NUCLEO-G071RB" in p: return ["-DSTM32G071xx", "-DSTM32G0", "-DUSE_HAL_DRIVER"], "G0"
    if "STM32F411RE-Nucleo" in p: return ["-DSTM32F411xE", "-DSTM32F4", "-DUSE_HAL_DRIVER"], "F4"
    return ["-DSTM32F411xE", "-DSTM32F4", "-DUSE_HAL_DRIVER"], "lib"

def discover(corpus):
    """returns [(suite, project, family, [files], [include dirs], extra defines)]"""
    projs = []
    cubes = [("a", "STM32CubeG0/Projects/NUCLEO-G071RB", ["Examples", "Examples_LL"]),
             ("b", "STM32CubeF4/Projects/STM32F411RE-Nucleo", ["Examples", "Examples_LL"])]
    for suite, base, kinds in cubes:
        for kind in kinds:
            for main in sorted(glob.glob(os.path.join(corpus, base, kind, "**", "Src", "main.c"), recursive=True)):
                proj = os.path.dirname(os.path.dirname(main))
                defs, fam = families(proj)
                if kind == "Examples_LL": defs = defs + ["-DUSE_FULL_LL_DRIVER"]
                files = [f for f in sorted(glob.glob(os.path.join(proj, "Src", "*.c"))) if not SKIP_FILES.match(os.path.basename(f))]
                incs = [os.path.join(proj, "Inc")]
                name = os.path.relpath(proj, os.path.join(corpus, base))
                projs.append((suite, f"{fam}/{name}", fam, files, incs, defs))
    ST_LIB = re.compile(r"(?i)^(drivers|cmsis|stm32\w+_hal_driver|stm32\w+_cmsis|bsp)$")      # ST's own library copies inside a project: the layer replaces them
    for d in sorted(glob.glob(os.path.join(corpus, "libs", "*"))):
        files, incdirs = [], set()
        for root, dirs, fs in os.walk(d):
            dirs[:] = [x for x in dirs if not x.startswith(".") and not ST_LIB.match(x)]
            rel = os.path.relpath(root, d).lower().split(os.sep)
            if any(f.endswith((".h", ".hpp")) for f in fs): incdirs.add(root)           # third-party headers stay on the path (lwrb, FatFs, FreeRTOS copies)
            if any(x in SKIP_DIRS for x in rel): continue                                 # but their sources are not part of the corpus
            for f in fs:
                if f.endswith(".c") and not SKIP_FILES.match(f): files.append(os.path.join(root, f))
        defs, fam = families(d)
        projs.append(("c", "lib/" + os.path.basename(d), fam, sorted(files), sorted(incdirs), defs))
    return projs

ERR = re.compile(r"^(?P<file>[^:\n]+):(?P<line>\d+):(?P<col>\d+): (?P<sev>fatal error|error): (?P<msg>.*)$")
PATS = [
    ("header", re.compile(r"'([^']+)' file not found")),
    ("ident", re.compile(r"use of undeclared identifier '([^']+)'")),
    ("ident", re.compile(r"call to undeclared (?:function|library function) '([^']+)'")),
    ("ident", re.compile(r"implicit declaration of function '([^']+)'")),
    ("type", re.compile(r"unknown type name '([^']+)'")),
    ("field", re.compile(r"no member named '([^']+)' in '(?:struct |union )?([^']+)'")),
    ("field", re.compile(r"field designator '([^']+)' does not refer to any field in type '(?:struct |union )?([^']+)'")),
]
ST_NAME = re.compile(r"^(HAL|LL|BSP|__HAL|__LL|GPIO|TIM|UART|USART|LPUART|I2C|SPI|ADC|DMA|RCC|FLASH|RTC|CRC|IWDG|WWDG|EXTI|NVIC|SYSCFG|PWR|CAN|SD|SDIO|FMC|DAC|CORTEX|SysTick|IRQn|HSE|HSI|LSE|LSI|SYSTICK|DBGMCU|OPAMP|COMP|USB|ETH|QSPI|SAI|I2S|LTDC|DMA2D|JPEG|HASH|RNG|CEC|IRDA|SMARTCARD|WAKEUP|TAMP|FDCAN|UCPD|DCMI|SWPMI|LPTIM|CRS|PCD|HCD|SRAM|NAND|NOR|SDRAM|MDMA|HRTIM|SPDIFRX|DFSDM|VREFBUF|MMC|NVIC)[A-Za-z0-9]*_?")
PROJECT_DEFINED = re.compile(r"(Struct|InitStruct)$|(_Pin|_GPIO_Port|_PIN|_PORT)$|^h[a-z]+[0-9]*$|^(MX_|Error_Handler$|SystemClock_Config$)")

def normalize(msg):
    for kind, rx in PATS:
        m = rx.search(msg)
        if m:
            if kind == "field": return kind, f"{m.group(2)}.{m.group(1)}"
            return kind, m.group(1)
    return None

def compile_file(job):
    cc, sdk, out, fwd, f, incs, defs, label = job
    arch = T["arch"] if T else ARCH
    base = os.path.join(out, "obj", label.replace("/", "__"))
    os.makedirs(base, exist_ok=True)
    # a hash of the file's whole path in every object and stub folder name: two files with one basename in one project (two main.c, two utils.c) must not share an object
    # (parallel jobs would overwrite it and the link check could read the wrong one) or a stub folder
    tag = hashlib.md5(f.encode()).hexdigest()[:8]
    obj = os.path.join(base, os.path.basename(f) + "." + tag + ".o")
    stubdir = os.path.join(base, os.path.basename(f) + "." + tag + ".stub")
    errors, missing_stub = [], []
    for attempt in range(8):
        cmd = [cc + "/bin/tiarmclang", *arch, "-O0", "-w", *STRICT, "-ferror-limit=0", *T["defs"], "-c", f, "-o", obj,
               *defs, *T["force"], "-I" + os.path.dirname(f)]
        for i in incs: cmd.append("-I" + i)
        cmd += ["-I" + fwd, "-I" + stubdir, *["-I" + i for i in T["incs"]]]
        r = subprocess.run(cmd, capture_output=True, text=True)
        errors = []
        for line in r.stderr.splitlines():
            m = ERR.match(line)
            if m:
                errors.append((m.group("sev"), m.group("msg"), os.path.basename(m.group("file")) + ":" + m.group("line")))
        hdr = [normalize(e[1]) for e in errors if e[0] == "fatal error"]
        hdr = [h[1] for h in hdr if h and h[0] == "header"]
        if hdr and not hdr[0].startswith("stm32"):          # a header that is not ST's: stub it empty and look further
            p = os.path.join(stubdir, hdr[0]); os.makedirs(os.path.dirname(p), exist_ok=True); open(p, "w").close()
            missing_stub.append(hdr[0]); continue
        break
    syms, other_where = [], []
    for sev, msg, where in errors:
        n = normalize(msg)
        syms.append(list(n) if n else ["other", msg[:90]])
        if not n and len(other_where) < 6: other_where.append(where + " " + msg[:100])
    return {"file": f, "label": label, "ok": r.returncode == 0 and not errors, "obj": obj if r.returncode == 0 else None,
            "ext_headers": missing_stub, "symbols": syms, "other_where": other_where, "n_errors": len(errors)}

# A file that calls a function nothing declared compiled before (the implicit declaration was a warning, and -w hid it): it counts as failing now (2026-12-08)
STRICT = ["-Werror=implicit-function-declaration"]

FWD_MEM = {}
def fwd_write(out, paths, body, have_dir, cache):
    """fwd_headers.write with the corpus scan remembered in `cache` (a JSON file): same files out, no second walk of the corpus."""
    if not cache: return fwd_headers.write(out, paths, body, have_dir)
    if not FWD_MEM and os.path.exists(cache): FWD_MEM.update(json.load(open(cache)))
    key = "|".join(paths)
    if key not in FWD_MEM:
        have, want = set(), set()
        for p in paths:
            for root, dirs, files in os.walk(p):
                vendored = any(fwd_headers.VENDORED.match(x) for x in os.path.relpath(root, p).split(os.sep))
                if not vendored: have.update(f for f in files if f.endswith((".h", ".hpp")))
                for f in files:
                    if f.endswith((".c", ".h", ".cpp", ".hpp")):
                        try: t = open(os.path.join(root, f), errors="replace").read()
                        except OSError: continue
                        want.update(fwd_headers.PAT.findall(t))
        FWD_MEM[key] = {"have": sorted(have), "want": sorted(want)}
        json.dump(FWD_MEM, open(cache, "w"))
    have = set(os.listdir(have_dir or os.path.join(fwd_headers.HERE, "include"))) | set(FWD_MEM[key]["have"])
    os.makedirs(out, exist_ok=True)
    for n in sorted(set(FWD_MEM[key]["want"]) - have):
        with open(os.path.join(out, n), "w") as fh: fh.write(body or fwd_headers.FWD_BODY)

def nm(cc, objs, flags):
    if not objs: return []
    r = subprocess.run([cc + "/bin/tiarmnm", *flags, *objs], capture_output=True, text=True)
    return [l.split()[-1] for l in r.stdout.splitlines() if l.strip() and not l.endswith(":")]

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--corpus", required=True); ap.add_argument("--out", required=True); ap.add_argument("--report", required=True)
    ap.add_argument("--json"); ap.add_argument("--jobs", type=int, default=4); ap.add_argument("--label", default="run")
    ap.add_argument("--layer", help="folder with stm32_hal_mspm0.h to test (default: this layer); lets a snapshot be measured while the layer is edited")
    ap.add_argument("--reuse-fwd", action="store_true", help="keep the forwarder headers from an earlier run in --out (the corpus has not changed)")
    ap.add_argument("--target", default="mspm0", choices=["mspm0", "am13e230", "am13e230-compat"] + sorted(JT), help="mspm0 (default): the lab's layer in this folder's parent; am13e230: TI's STM32G4 layer in the AM13E2x SDK, checked against its prebuilt libraries")
    ap.add_argument("--suite", default="default", choices=["default", "middleware"], help="default: the 793-file corpus of CORPUS.md; middleware: ST's Applications/FreeRTOS, FatFs and LwIP (CORPUS-middleware.md), reported as its own lines")
    ap.add_argument("--fwd-cache", help="JSON file that remembers which ST header names each project includes, so a second target does not read the corpus again (speed only; the forwarders written are the same)")
    ap.add_argument("--allow-implicit", action="store_true", help="the pre-2026-12-08 rule: a call to an undeclared function is not an error (reproduces the old numbers)")
    ap.add_argument("--only", help="substring filter on project name (quick runs)")
    a = ap.parse_args()
    global LAYER
    if a.layer: LAYER = os.path.abspath(a.layer)
    global T, STRICT
    if a.allow_implicit: STRICT = []
    if a.target in JT: sdk, cc = tool_path(JT[a.target]["sdk"]), tool_path("ticlang")
    else: sdk, cc = am13_tool_paths() if a.target.startswith("am13e230") else tool_paths()
    T = make_target(a.target, sdk)
    os.makedirs(a.out, exist_ok=True)
    if a.suite == "middleware":
        import middleware_suite
        projs = middleware_suite.discover(a.corpus, sdk + "/kernel/freertos/Source")
    else: projs = discover(a.corpus)
    projs = [p for p in projs if not a.only or a.only in p[1]]
    jobs, meta = [], {}
    for suite, name, fam, files, incs, defs in projs:
        fwd = os.path.join(a.out, "fwd", name.replace("/", "__"))
        if not (a.reuse_fwd and os.path.isdir(fwd)): fwd_write(fwd, [os.path.join(a.corpus, "libs", name[4:]) if suite == "c" else os.path.dirname(os.path.dirname(files[0]))], T["fwd_body"], T["fwd_have"] or T.get("fwd_have_dir"), a.fwd_cache)
        if suite == "c":   # libraries that expect the user's main.h: the harness supplies the include, nothing else
            src = " ".join(open(f, errors="replace").read() for f in files[:200])
            if '"main.h"' in src and not any(os.path.exists(os.path.join(i, "main.h")) for i in incs):
                open(os.path.join(fwd, "main.h"), "w").write(T["main_h"])
        for f in files:
            jobs.append((cc, sdk, a.out, fwd, f, incs, defs, name))
            meta[f] = (suite, name, fam)
    # the layer's own object, for the link check
    shim_objs = []
    shim_status = []
    for i, c in enumerate([] if T["libs"] or ("layer_dir" in T and T["layer_dir"] is None) else sorted(glob.glob(os.path.join(T.get("layer_dir") or LAYER, "stm32_*.c")))):
        o = os.path.join(a.out, f"shim{i}.o"); shim_objs.append(o)
        if os.path.exists(o): os.unlink(o)
        if T.get("scan"):      # a target from targets.json: the layer is built with that device's flags, and what fails to build is recorded
            r = subprocess.run([cc + "/bin/tiarmclang", *T["shim_arch"], "-O2", "-w", "-ferror-limit=0", *T["shim_defs"], *T["shim_force"], "-c", c, "-o", o,
                                *["-I" + x for x in T["shim_incs"]]], capture_output=True, text=True)
            errs = [l for l in r.stderr.splitlines() if ": error:" in l or "fatal error:" in l]
            shim_status.append({"source": os.path.basename(c), "ok": r.returncode == 0, "errors": len(errs), "first": [e.split(": ", 1)[-1][:140] for e in errs[:3]]})
            continue
        subprocess.run([cc + "/bin/tiarmclang", *ARCH, "-O2", "-w", "-D__MSPM0G3507__", "-D__USE_SYSCONFIG__", "-c", c, "-o", o,
                        "-I" + LAYER, "-I" + sdk + "/source/third_party/CMSIS/Core/Include", "-I" + sdk + "/source"], capture_output=True)
    if a.suite == "middleware":
        import middleware_suite
        for i, c in enumerate(middleware_suite.EXTRA_LAYER_SRCS):
            o = os.path.join(a.out, f"mwlayer{i}.o"); shim_objs.append(o)
            subprocess.run([cc + "/bin/tiarmclang", *ARCH, "-O2", "-w", "-D__MSPM0G3507__", "-D__USE_SYSCONFIG__", "-c", c, "-o", o, "-include", os.path.join(LAYER, "stm32_hal_mspm0.h"),
                            "-I" + LAYER, "-I" + LAYER + "/include", "-I" + sdk + "/source/third_party/CMSIS/Core/Include", "-I" + sdk + "/source"], capture_output=True)
    for i, c in enumerate(T.get("compat_srcs", [])):   # the companion's own sources: objects for the link check, built with the same flags as the files under test
        o = os.path.join(a.out, f"compat{i}.o"); shim_objs.append(o)
        r = subprocess.run([cc + "/bin/tiarmclang", *T["arch"], "-O2", "-w", *T["defs"], "-c", c, "-o", o, *["-I" + x for x in T["incs"]]], capture_output=True, text=True)
        if r.returncode: print("companion source failed:", c, r.stderr[:600], file=sys.stderr)
    with cf.ThreadPoolExecutor(a.jobs) as ex: res = list(ex.map(compile_file, jobs))
    for r in res: r["suite"], r["project"], r["family"] = meta[r["file"]]; r["file"] = os.path.relpath(r["file"], a.corpus)
    # link check per project
    shim_defs = set(nm(cc, [o for o in (T["libs"] and T["libs"] + shim_objs or shim_objs) if os.path.exists(o)], ["-g", "--defined-only"]))   # am13e230: the symbols of the layer's prebuilt library and the SDK libraries build.sh links with it
    byproj = collections.defaultdict(list)
    for r in res: byproj[r["project"]].append(r)
    LINKRX = re.compile(r"^(SD_IO_|HAL_|HAL[A-Z]|LL_|BSP_|__HAL|SystemClock|SystemCoreClock|SystemInit|uwTick|UART_|SPI_|I2C_|TIM_|ADC_|DMA_|RCC_|RTC_|FLASH_|CRC_)")
    link = collections.defaultdict(set)
    def scan(proj):
        rs = byproj[proj]
        objs = [r["obj"] for r in rs if r["obj"] and os.path.exists(r["obj"])]
        defd, und = set(shim_defs), collections.defaultdict(set)
        if objs:
            out = subprocess.run([cc + "/bin/tiarmnm", "-A", "-g", *objs], capture_output=True, text=True).stdout
            for line in out.splitlines():
                m = re.match(r"^(.*\.o):\s*(?:[0-9a-fA-F]*)\s+([A-Za-z])\s+(\S+)$", line)
                if not m: continue
                f, kind, sym = m.groups()
                if kind == "U": und[f].add(sym)
                else: defd.add(sym)
        for r in rs:
            r["absent_refs"] = sorted(sy for sy in und.get(r["obj"], ()) if sy.startswith("fr_absent_")) if r["obj"] else []
            r["undef_hl"] = sorted(sy for sy in und.get(r["obj"], ()) if LINKRX.match(sy)) if r["obj"] else []
            r["link_missing"] = sorted(sy for sy in und.get(r["obj"], ()) if sy not in defd and LINKRX.match(sy)) if r["obj"] else []
            r["ok_compile"] = r["ok"]; r["ok"] = r["ok"] and not r["link_missing"]
    with cf.ThreadPoolExecutor(a.jobs) as ex: list(ex.map(scan, list(byproj)))
    for r in res:
        for sy in r["link_missing"]: link[sy].add(r["project"])
    layer = None
    if T.get("scan"):
        import stubscan
        okobjs = [o for o in shim_objs if os.path.exists(o)]
        dl = nm(cc, okobjs, ["-g", "--undefined-only"])                       # DriverLib calls the layer makes that this chip's library lacks
        dlmiss = []
        if T.get("driverlib") and os.path.exists(T["driverlib"]):
            have = set(nm(cc, [T["driverlib"]], ["-g", "--defined-only"]))
            dlmiss = sorted({s for s in dl if s.startswith("DL_") and s not in have})
        layer = {"target": a.target, "sources": shim_status, "stubs": stubscan.scan(cc, okobjs, set(dlmiss))}
        layer["driverlib_missing"] = dlmiss
        layer["absent_refs"] = sorted({s for s in dl if s.startswith("fr_absent_")})
    if a.json: json.dump({"files": res, "link": {k: sorted(v) for k, v in link.items()}, **({"layer": layer} if layer else {})}, open(a.json, "w"), indent=1)
    write_report(a, res, link, projs)

def write_report(a, res, link, projs):
    M = len(res)
    def counts(rs):
        strict = sum(1 for r in rs if r["ok"])
        return strict
    blocked = collections.Counter(); alone = collections.Counter(); proj_of = collections.defaultdict(set); ex = {}
    projdef = collections.Counter(); ext = collections.Counter(); other = collections.Counter()
    clean_st = 0; ext_only = 0; fail_st = []; lk_files = collections.Counter()
    for r in res:
        has_ext = bool(r["ext_headers"])
        for h in r["ext_headers"]: ext[h] += 1
        st = {}
        for kind, name in r["symbols"]:
            if kind == "header":
                if name.startswith("stm32") or True: st[("header", name)] = 1
                continue
            if kind == "other": other[name] += 1; continue
            base = name.split(".")[0]
            if PROJECT_DEFINED.search(base): projdef[name] += 1; continue
            if has_ext and not ST_NAME.match(base): continue          # cascade from a stubbed non-ST header
            st[(kind, name)] = 1
        st = {k: v for k, v in st.items() if not (k[0] == "header" and k[1] in r["ext_headers"])}
        r["_st"] = sorted(st)
        for sy in r.get("link_missing", []): lk_files[sy] += 1
        if r["ok"]: clean_st += 1
        elif not st and not any(True for k, n in r["symbols"] if k == "other"):
            ext_only += 1
        for k in st:
            blocked[k] += 1; proj_of[k].add(r["project"]); ex.setdefault(k, r["file"])
            if len(st) == 1 and not any(kk == "other" for kk, _ in r["symbols"]): alone[k] += 1
    suites = {"m1": "ST Applications/FreeRTOS on Nucleo boards (G0, F4, F7)", "m2": "ST Applications/FatFs on Nucleo boards", "m3": "ST Applications/LwIP on Nucleo boards", "m4": "ST Applications/LwIP on other boards (board support packages)"} if a.suite == "middleware" else {"a": "ST examples, STM32CubeG0, NUCLEO-G071RB (Examples, Examples_LL)", "b": "ST examples, STM32CubeF4, STM32F411RE-Nucleo (Examples, Examples_LL)", "c": "third-party libraries"}
    L = []
    nproj = len({r["project"] for r in res})
    ok_total = sum(1 for r in res if r["ok"]); ok_compile = sum(1 for r in res if r["ok_compile"])
    # a file passes the headline when the compile has no error at all; files held back only by a non-ST dependency are listed apart
    L.append(f"# Coverage run: {a.label}\n")
    L.append(f"**{ok_total} of {M} files compile unchanged** ({nproj} projects). A file counts only when the compile has no error at all and every `HAL_`/`LL_`/`BSP_` function it calls has a body in the layer (the link check below). Compile alone: {ok_compile} of {M}.\n")
    mw = a.suite == "middleware"       # the middleware report also shows the compile-only count: its LwIP files need an Ethernet MAC the MSPM0 does not have, so they cannot link
    L.append("| Suite | Files | Compile unchanged | " + ("Compile only | " if mw else "") + "Projects | Projects with every file clean |\n|---|---|---|" + ("---|" if mw else "") + "---|---|")
    for s, t in suites.items():
        rs = [r for r in res if r["suite"] == s]
        ps = collections.defaultdict(list)
        for r in rs: ps[r["project"]].append(r["ok"])
        L.append(f"| {t} | {len(rs)} | {sum(r['ok'] for r in rs)} | " + (f"{sum(r['ok_compile'] for r in rs)} | " if mw else "") + f"{len(ps)} | {sum(all(v) for v in ps.values())} |")
    mainc = [r for r in res if r["suite"] in "ab" and r["file"].endswith("Src/main.c")]
    L.append(f"\nST example `main.c` files alone: {sum(r['ok'] for r in mainc)} of {len(mainc)} compile unchanged.\n")
    L.append("## Missing symbols, ranked by files blocked\n")
    L.append("`alone` is the number of files where this symbol is the only thing missing: adding it unblocks them at once.\n")
    L.append("| # | Kind | Symbol | Files | Projects | Alone | First seen in |\n|---|---|---|---|---|---|---|")
    for i, (k, n) in enumerate(sorted(blocked.items(), key=lambda x: (-x[1], -len(proj_of[x[0]]), x[0][1]))[:80], 1):
        L.append(f"| {i} | {k[0]} | `{k[1]}` | {n} | {len(proj_of[k])} | {alone[k]} | {ex[k]} |")
    L.append(f"\n{len(blocked)} distinct missing symbols in all; the table shows the top 80.\n")
    L.append("## Called but defined nowhere (declared in the header, no body in the layer)\n")
    L.append("| Symbol | Files | Projects |\n|---|---|---|")
    for s, ps in sorted(link.items(), key=lambda x: (-lk_files[x[0]], x[0]))[:60]: L.append(f"| `{s}` | {lk_files[s]} | {len(ps)} |")
    L.append("\n## Not counted against the layer\n")
    L.append("Names the user's own project supplies (pin names from CubeMX, handle variables), by files:\n")
    L.append(", ".join(f"`{k}` {v}" for k, v in projdef.most_common(30)) or "none")
    L.append("\n\nNon-ST headers the harness stubbed empty so the compile could continue (a dependency, not a HAL gap):\n")
    L.append(", ".join(f"`{k}` {v}" for k, v in ext.most_common(40)) or "none")
    L.append(f"\n\nFiles held back only by those headers: {ext_only}.\n")
    L.append("\nErrors with no ST symbol in them (syntax, cascades, language features), top 25:\n")
    for k, v in other.most_common(25): L.append(f"- {v}x {k}")
    open(a.report, "w").write("\n".join(L) + "\n")
    print(L[2]); print(f"report: {a.report}")

if __name__ == "__main__":
    main()
