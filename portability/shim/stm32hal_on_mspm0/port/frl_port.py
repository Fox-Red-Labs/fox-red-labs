#!/usr/bin/env python3
"""frl port: an STM32CubeMX project folder in; a TI image and one port report out.

  python3 tools/frl/frl.py port <st-project> --to <board>|auto [--out DIR] [--ioc FILE] [--no-st-build]
  python3 tools/frl/frl.py port <st-project> --fit [--out DIR]       (which TI part fits: ranked table, no build)
                                              [--flash --probe SERIAL --console /dev/cu.X [--seconds N]]

Steps, each with a line on the terminal; the run stops at the first step it cannot do and says why (the report is still written):
  1 intake   find the .ioc and the project's own sources (.c, .cpp, .cc, .cxx), include folders (.h, .hpp) and defines (Makefile, .cproject, Keil .uvprojx or the folder layout)
  2 pins     cubemx/ioc2ti.py picks the TI pins and writes the SysConfig file and st_pinmap.h
  3 check    every source file is compiled alone against the layer, all errors kept (these are the lines a person must change); a C++ file with -std=gnu++14 -fno-exceptions -fno-rtti -fno-threadsafe-statics (the project's standard when it names one)
  4 build    build.sh (or st_middleware/freertos/build_rtos.sh for a CMSIS-RTOS project) links the image
  3b suggest for each error line that is a mechanical register access (USART DR, GPIO BSRR/BRR/ODR/IDR, timer CCRn/ARR/CNT) with one certain HAL call, <out>/suggested.patch and a
             'Suggested changes' section; the project is never edited. --try-suggested applies the patch to copies under <out>/try and checks again; when every file then compiles it builds the image from the copies
             (stage reached with the patch: check, build or image; port-report.json stage_reached holds the stage as fetched and with the patch)
  5 report   <out>/PORT-REPORT.md and port-report.json: a verdict block (what is left for a person), calls (carried, stand-in, missing), register touches, pins, clock, sizes against the ST build, lines to change
  6 flash    only with --flash: back up, flash, capture the console (run.sh under the probe lock)
Nothing in the project's own folder is edited or copied into this repository. Boards: the MSPM0 LaunchPad kits build.sh knows.
"""
import argparse, json, os, re, shutil, subprocess, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
LAYER = os.path.dirname(HERE)
REPO = os.path.abspath(os.path.join(LAYER, "..", "..", ".."))
sys.path.insert(0, os.path.join(LAYER, "cubemx")); sys.path.insert(0, os.path.join(LAYER, "coverage")); sys.path.insert(0, LAYER)

BOARDS = {  # board id -> device define for the host clock planner, Arm flags for the check pass
    "mspm0g3507": "MSPM0G3507", "mspm0g3519": "MSPM0G3519", "mspm0g5187": "MSPM0G5187",
    "mspm0l2228": "MSPM0L2228", "mspm0l1306": "MSPM0L1306", "mspm0c1104": "MSPM0C1104",
}
RTOS_BOARDS = ("mspm0g3507", "mspm0g3519")          # build_rtos.sh's boards
ARCH = ["-mcpu=cortex-m0plus", "-march=thumbv6m", "-mfloat-abi=soft", "-mthumb"]
class _SkipDirs:
    """Folders the project's sources are never read from: a name that starts with a dot (.git, .metadata, .settings, .vscode, .idea), an IDE or build output folder
    (Debug, Release, build, cmake-build-*), and the folders named here."""
    NAMES = {"Debug", "Release", "build", "Build", "MDK-ARM", "EWARM", "out", "docs", "doc", "test", "tests"}
    def __contains__(self, name): return name in self.NAMES or name.startswith(".") or name.startswith("cmake-build")

SKIP_DIRS = _SkipDirs()
VENDORED = re.compile(r"(^|/)(Drivers/(STM32\w+_HAL_Driver|CMSIS)|Middlewares/Third_Party/FreeRTOS|Middlewares/ST)(/|$)")
CPP_EXT = (".cpp", ".cc", ".cxx")                   # C++ sources; headers .h .hpp .hh .hxx
HDR_EXT = (".h", ".hpp", ".hh", ".hxx")
CXX_DEFAULT = ["-std=gnu++14", "-fno-exceptions", "-fno-rtti", "-fno-threadsafe-statics"]      # what an STM32CubeIDE C++ project passes
SKIP_FILES = re.compile(r"^(startup_.*|system_stm32.*\.c|syscalls\.c|sysmem\.c)$")
ST_CPU = {"F0": "cortex-m0", "G0": "cortex-m0plus", "L0": "cortex-m0plus", "C0": "cortex-m0plus", "F1": "cortex-m3", "L1": "cortex-m3", "F2": "cortex-m3",
          "F3": "cortex-m4", "F4": "cortex-m4", "L4": "cortex-m4", "G4": "cortex-m4", "WB": "cortex-m4", "F7": "cortex-m7", "H7": "cortex-m7"}
ST_FPU = {"F3": "fpv4-sp-d16", "F4": "fpv4-sp-d16", "L4": "fpv4-sp-d16", "G4": "fpv4-sp-d16", "WB": "fpv4-sp-d16", "F7": "fpv5-sp-d16", "H7": "fpv5-d16"}


class Stop(Exception):
    """The first thing the tool cannot do. `step` names where, the message says what and what to do."""
    def __init__(self, step, msg, errors=None): super().__init__(msg); self.step = step; self.errors = errors or []      # errors: the compiler's errors a build step found, as the check's records


def say(step, msg): print(f"[{step}] {msg}", flush=True)


def tools():
    out = subprocess.run(["bash", "-c", f". '{REPO}/tools/frl/toolpaths.sh' && echo \"$SDK\" && echo \"$CC\""], capture_output=True, text=True).stdout.split("\n")
    if len(out) < 2 or not os.path.isdir(out[0]) or not os.path.isdir(out[1]): raise Stop("intake", "MSPM0 SDK or TI Arm Clang not found (tools/frl/toolpaths.sh)")
    return out[0], out[1]


# ------------------------------------------------------------------ 1 intake
def intake(root, ioc_arg=None):
    root = os.path.abspath(root)
    if not os.path.isdir(root): raise Stop("intake", f"{root} is not a folder")
    iocs = []
    for d, dirs, files in os.walk(root):
        dirs[:] = [x for x in dirs if x not in SKIP_DIRS]
        iocs += [os.path.join(d, f) for f in files if f.endswith(".ioc")]
    if ioc_arg: ioc = os.path.abspath(ioc_arg)
    elif not iocs: raise Stop("intake", "no .ioc file in the project: the pin and clock intake needs the CubeMX file (pass --ioc if it lives elsewhere)")
    else:
        iocs.sort(key=lambda p: (p.count(os.sep), p)); ioc = iocs[0]
        if len(iocs) > 1 and iocs[0].count(os.sep) == iocs[1].count(os.sep):
            raise Stop("intake", "more than one .ioc at the same depth; name one with --ioc: " + ", ".join(os.path.relpath(p, root) for p in iocs[:6]))
    proj = os.path.dirname(ioc)
    props = dict(l.split("=", 1) for l in open(ioc, errors="replace").read().splitlines() if "=" in l and not l.startswith("#"))
    fam = props.get("Mcu.Family", "")[5:]          # STM32F4 -> F4
    srcs, cpp, incs, startups, lds, mw = [], [], set(), [], [], set()
    for d, dirs, files in os.walk(proj):
        dirs[:] = sorted(x for x in dirs if x not in SKIP_DIRS)
        rel = os.path.relpath(d, proj).replace(os.sep, "/")
        for f in files:
            if re.match(r"startup_stm32.*\.[sS]$", f): startups.append(os.path.join(d, f))
            if f.endswith(".ld"): lds.append(os.path.join(d, f))
        if VENDORED.search(rel):
            if "FreeRTOS" in rel: mw.add("FREERTOS")
            if "STM32_USB_Device_Library" in rel: mw.add("USB_DEVICE")
            if "STM32_USB_Host_Library" in rel: mw.add("USB_HOST")
            continue
        if "Third_Party/FatFs" in rel: mw.add("FATFS")
        if "Third_Party/LwIP" in rel: mw.add("LWIP")
        for f in sorted(files):
            p = os.path.join(d, f)
            if f.endswith(HDR_EXT): incs.add(d)
            elif f.endswith(".c") and not SKIP_FILES.match(f): srcs.append(p)
            elif f.endswith(CPP_EXT): cpp.append(p)
    # FatFs carries option files for every code page; a project compiles one (or none)
    srcs = [s for s in srcs if not re.search(r"FatFs/src/option/(cc\d+|ccsbcs|unicode)\.c$", s.replace(os.sep, "/")) or _fatfs_option_used(proj, s)]
    listed, defs = _project_file(proj)
    try_keil = listed is None and not defs
    if try_keil:                 # no Makefile and no .cproject: a Keil project says the same three things
        listed, defs, kincs = _keil_project(proj)
        incs |= {i for i in kincs if not VENDORED.search(os.path.relpath(i, proj).replace(os.sep, "/"))}
    srcs = srcs + cpp                               # one list, C first: the check pass and the build compile each file by its own extension
    spec = source_list(proj, keil=try_keil)                        # what the project says it builds, matched by path (a file of the same name in another folder is another file)
    how = "folder walk"
    dropped = []
    if spec:                                        # the project file names what is built: a file it leaves out is not part of the program
        keep = [s for s in srcs if in_source_list(spec, s)]
        if keep:
            dropped = [s for s in srcs if not in_source_list(spec, s)]; srcs = keep; how = spec["kind"]
        else: how = "folder walk (the %s names no file this tool found)" % spec["kind"]
    cpp = [s for s in srcs if s.endswith(CPP_EXT)]
    mcu = props.get("Mcu.CPN") or props.get("Mcu.UserName") or props.get("Mcu.Name", "")
    dev = next((x for x in defs if re.match(r"STM32[A-Z]\w+x\w*$", x)), None) or _device_define(proj, mcu, fam)
    part = (mcu[:9] or "stm32" + fam).lower()       # start-up files of other parts sit in the vendored tree (templates, CMSIS tests): take the one that names this part
    named = [x for x in startups if os.path.basename(x).lower().startswith("startup_" + part)]
    startup = (named or [x for x in startups if not re.search(r"/(Templates?|Test|Tests|NN|DSP)(/|$)", x.replace(os.sep, "/"))] or startups or [None])[-1]
    if not dev and startup and (named or len(startups) == 1):                         # startup_stm32f411xe.s -> STM32F411xE, startup_stm32g030xx.s -> STM32G030xx
        m = re.match(r"startup_(stm32[a-z]\d+\w*?)(x\w)?\.", os.path.basename(startup).lower())
        if m: dev = m.group(1).upper() + ("x" + (m.group(2)[1] if m.group(2)[1] == "x" else m.group(2)[1].upper()) if m.group(2) else "")
    if not dev: dev = "STM32" + fam + "xx"
    defs = [x for x in defs if x not in ("DEBUG",) and not x.startswith("USE_HAL_DRIVER")]
    mw_ioc, mw_missing = ioc_middleware(props, proj)
    mw_missing = [m for m in mw_missing if m not in mw]
    wrap, frdir = None, None
    if "FREERTOS" in mw:
        frdir = next((os.path.join(dp, "FreeRTOS") for dp, dn, _ in os.walk(proj) if "FreeRTOS" in dn and "Third_Party" in dp), None)
        v2 = any(os.path.isdir(os.path.join(dp, "CMSIS_RTOS_V2")) for dp, _, _ in os.walk(os.path.join(proj, "Middlewares")))
        wrap = "v2st" if v2 else "v1"
    return {"root": root, "proj": proj, "ioc": ioc, "family": fam, "mcu": props.get("Mcu.UserName") or props.get("Mcu.Name", ""), "device_define": dev,
            "defs": ["USE_HAL_DRIVER", dev] + [x for x in defs if x != dev], "srcs": srcs, "cpp": cpp, "source_list": how, "cxxflags": cxx_flags(proj) if cpp else [], "incs": sorted(incs), "dropped": dropped,
            "startup": startup, "lds": lds, "middleware": sorted(mw), "rtos_wrap": wrap, "freertos_dir": frdir, "props": props,
            "mw_ioc": mw_ioc, "mw_missing": mw_missing, "empty_submodules": empty_submodules(proj, root)}


MW_OF_IOC = {"FREERTOS": "FREERTOS", "USB_DEVICE": "USB_DEVICE", "USB_HOST": "USB_HOST", "FATFS": "FATFS", "LWIP": "LWIP"}       # the .ioc's Mcu.IPn names that are middleware
MW_FILE = {"FREERTOS": "FreeRTOS.h", "USB_DEVICE": "usbd_core.h", "USB_HOST": "usbh_core.h", "FATFS": "ff.h", "LWIP": "lwip"}      # a file that is in the tree when the middleware is
MW_HEADER = {"FREERTOS": re.compile(r"(FreeRTOS|task|queue|semphr|timers|event_groups|croutine|list|portmacro|projdefs|stream_buffer|message_buffer|cmsis_os2?)\.h$"),
             "USB_DEVICE": re.compile(r"(^|/)usbd_\w+\.h$"), "USB_HOST": re.compile(r"(^|/)usbh_\w+\.h$"),
             "FATFS": re.compile(r"(^|/)(ff|diskio|ff_gen_drv)\.h$"), "LWIP": re.compile(r"^(lwip|netif)/|(^|/)ethernetif\.h$")}
MW_TITLE = {"FREERTOS": "FreeRTOS", "USB_DEVICE": "USB device", "USB_HOST": "USB host", "FATFS": "FatFs", "LWIP": "LwIP", "USBPD": "USB Power Delivery"}
# Headers that name a middleware by its own file names, for a project whose CubeMX file does not list the middleware (an older CubeMX, or a project that dropped the folder): when the project does not carry
# the middleware's marker file either, the include is held the same way. The FreeRTOS pattern is narrower than MW_HEADER (task.h and list.h are common names in a project's own libraries).
MW_INFERRED = {"FREERTOS": re.compile(r"(^|/)(FreeRTOS|cmsis_os2?)\.h$"), "USB_DEVICE": MW_HEADER["USB_DEVICE"], "USB_HOST": MW_HEADER["USB_HOST"], "FATFS": MW_HEADER["FATFS"],
               "USBPD": re.compile(r"(^|/)usbpd_\w+\.h$")}
MW_FILE["USBPD"] = "usbpd_core.h"


def ioc_middleware(props, proj):
    """(middleware the CubeMX file enables, the ones of those whose sources are not in the project folder). CubeMX writes the sources of its middleware into the project,
    or the project leaves them out and CubeMX regenerates them; the .ioc says which was meant."""
    named = sorted({MW_OF_IOC[v] for k, v in props.items() if re.fullmatch(r"Mcu\.IP\d+", k) and v in MW_OF_IOC})
    missing = []
    for m in named:
        found = False
        for d, dirs, files in os.walk(proj):
            dirs[:] = [x for x in dirs if x not in SKIP_DIRS]
            if MW_FILE[m] in files or MW_FILE[m] in dirs: found = True; break
        if not found: missing.append(m)
    return named, missing


def empty_submodules(proj, root):
    """Paths of git submodules whose folder is empty (cloned without --recurse-submodules). Reads .gitmodules in the project folder, in the folder given and in each parent up to the
    git root. Names are relative to the folder holding that .gitmodules file. Nothing is fetched."""
    out, seen = [], set()
    d = os.path.abspath(proj); top = os.path.abspath(root)
    chain = []
    while True:
        chain.append(d)
        if os.path.exists(os.path.join(d, ".git")) or os.path.dirname(d) == d: break
        d = os.path.dirname(d)
    for d in dict.fromkeys([os.path.abspath(proj), top] + chain):
        gm = os.path.join(d, ".gitmodules")
        if not os.path.isfile(gm): continue
        for m in re.finditer(r"^\s*path\s*=\s*(.+?)\s*$", open(gm, errors="replace").read(), re.M):
            p = os.path.normpath(os.path.join(d, m.group(1)))
            if p in seen: continue
            seen.add(p)
            if os.path.isdir(p) and not os.listdir(p): out.append(m.group(1))
    return out


FLASH_ORDER = "468BCDEFGHIZ"

def _device_define(proj, mcu, fam):
    """ST's device define for the part the CubeMX file names: the entry of the project's own CMSIS family header (stm32g4xx.h) that fits it. None when the header is not in the project."""
    if len(mcu) < 11: return None
    want = "stm32%sxx.h" % fam.lower()
    for d, dirs, files in os.walk(proj):
        dirs[:] = [x for x in dirs if x not in (".git", "build", "Debug", "Release")]
        if want not in files: continue
        cands = [c for c in dict.fromkeys(re.findall(r"defined\s*\(?\s*(STM32[A-Z]\w+)", open(os.path.join(d, want), errors="replace").read())) if c[:9] == mcu[:9].upper()]
        fit = [c for c in cands if re.match("".join("." if ch == "x" else re.escape(ch) for ch in c), mcu)]
        if fit: return max(fit, key=len)
        size = [c for c in cands if len(c) == 11 and c[9] == "x" and c[10] in FLASH_ORDER and mcu[10].upper() in FLASH_ORDER and FLASH_ORDER.index(c[10]) >= FLASH_ORDER.index(mcu[10].upper())]
        if size: return min(size, key=lambda c: FLASH_ORDER.index(c[10]))       # ST groups flash sizes under the largest: an F103C8 builds with STM32F103xB
        return cands[0] if len(cands) == 1 else None
    return None


STR_OR_COMMENT = re.compile(r'"(?:\\.|[^"\\\n])*"|//[^\n]*|/\*.*?\*/', re.S)
INSTANCE = re.compile(r"^\s*#\s*define\s+([A-Z][A-Z0-9_]*)\s+\(\(\s*\w+_TypeDef\s*\*\s*\)", re.M)

OWN_FUNCS = ("BSP_LED_Init", "BSP_LED_DeInit", "BSP_LED_On", "BSP_LED_Off", "BSP_LED_Toggle")      # layer functions a project may define itself (stm32_ll_mspm0.c leaves each out under FR_OWN_<name>)
OWN_FUNC_DEF = re.compile(r"\b(?:void|int|uint\w+|bool|static|extern|inline)\s+(?:\w+\s+)*\**\s*(" + "|".join(OWN_FUNCS) + r")\s*\(")

def own_funcs(text):
    """Names of the layer's own functions (OWN_FUNCS) that `text` (strings and comments already removed) declares or defines with a return type."""
    return sorted(set(OWN_FUNC_DEF.findall(text)))


def own_names(pj, outdir):
    """ST instance names (LCD, CAN) the layer defines for every family, that the project's own chip header does not have and its code uses: the project means
    an identifier of its own. Also the layer functions the project defines itself (BSP_LED_Init and its four siblings): the layer then leaves its own out.
    Writes <outdir>/fr_project_names.h with an #undef for each name and a `#define FR_OWN_<function> 1` for each function (stm32_hal_mspm0.h includes it) and
    returns the names. The #undef list is [] when the project does not carry its chip's CMSIS header (nothing says which names the chip has)."""
    want = pj["device_define"].lower() + ".h"
    hdr = next((os.path.join(d, want) for d, _, files in os.walk(pj["proj"]) if want in files), None)
    names = []
    text = STR_OR_COMMENT.sub(" ", " ".join(open(f, errors="replace").read() for f in project_files(pj)))
    if hdr:
        chip = set(INSTANCE.findall(open(hdr, errors="replace").read()))
        layer = set(INSTANCE.findall(open(os.path.join(LAYER, "stm32_hal_absent.h"), errors="replace").read())) - chip
        words = set(re.findall(r"\b[A-Z][A-Z0-9_]*\b", text))
        names = sorted(layer & words)
    funcs = pj["own_funcs"] = own_funcs(text)
    open(os.path.join(outdir, "fr_project_names.h"), "w").write("/* written by frl port: names this project uses as its own and its chip's ST header does not define */\n" + "".join(f"#undef {n}\n" for n in names)
        + ("/* layer functions the project defines itself: the layer leaves its own out */\n" + "".join(f"#define FR_OWN_{n} 1\n" for n in funcs) if funcs else ""))
    return names


CMSIS4_CORE = ("core_cmFunc.h", "core_cmInstr.h", "core_cmSimd.h")
CHIP_HDR = re.compile(r"^stm32[a-z]{1,2}\d[0-9a-z]{1,3}x[0-9a-z]\.h$")       # the part's own CMSIS header: stm32g431xx.h, stm32f103xb.h (not the family header stm32g4xx.h, which the layer already answers)
INCLUDE = re.compile(r'#\s*include\s*[<"]([^>"]+)[>"]')

def chip_headers(pj, outdir):
    """A project may include its chip header by the exact part name (stm32g431xx.h). ST's copy is a vendored folder the build leaves out, so the include fails with
    'file not found'. Writes a forwarder of that name into outdir, answering it the way the layer answers the family header (one include of the layer's header).
    Only names of that shape: never a USB or middleware header. Returns the names written."""
    have = {f.lower() for d in pj.get("incs", []) if os.path.isdir(d) for f in os.listdir(d)}
    want = set()
    for f in project_files(pj):
        try: want |= {os.path.basename(n).lower() for n in INCLUDE.findall(open(f, errors="replace").read())}
        except OSError: pass
    names = sorted(n for n in want - have if CHIP_HDR.match(n))
    for n in names: open(os.path.join(outdir, n), "w").write("/* written by frl port: the layer answers the chip header the project includes by its exact name */\n#include \"stm32_hal_mspm0.h\"\n")
    if pj.get("rtos_wrap") and pj.get("freertos_dir"):            # ST's CMSIS-RTOS v1 header includes the CMSIS 4 core headers, which sit in the vendored Drivers/CMSIS folder the build leaves out; the SDK's CMSIS 5 core has the same functions
        import glob
        wrapper = " ".join(open(f, errors="replace").read() for f in glob.glob(os.path.join(pj["freertos_dir"], "Source", "CMSIS_RTOS*", "cmsis_os*.h")))
        for n in CMSIS4_CORE:
            if n.lower() not in have and n in wrapper:
                open(os.path.join(outdir, n), "w").write("/* written by frl port: CMSIS 4 core header that ST's CMSIS-RTOS header includes; the SDK's CMSIS 5 core answers it */\n#include <cmsis_compiler.h>\n")
                names.append(n)
    return names


def _keil_project(proj):
    """(set of source basenames, defines, include folders) of the first target of a Keil .uvprojx, or (None, [], [])."""
    for d, dirs, files in os.walk(proj):
        dirs[:] = sorted(x for x in dirs if x not in (".git", "Drivers", "Middlewares"))      # MDK-ARM, where the file lives, is a folder the source walk skips
        for f in sorted(files):
            if not f.endswith(".uvprojx"): continue
            t = open(os.path.join(d, f), errors="replace").read()
            t = (re.search(r"<Target>.*?</Target>", t, re.S) or [t])[0]
            c = "".join(re.findall(r"<Cads>.*?</Cads>", t, re.S))                    # the C compiler's settings: the target's block first, then any group's or file's
            one = lambda tag: next((x for x in re.findall(r"<%s>([^<]*)</%s>" % (tag, tag), c) if x.strip()), "")
            srcs = {os.path.basename(x.replace("\\", "/")) for x in re.findall(r"<FilePath>([^<]+\.(?:[cC]|cpp|cc|cxx))</FilePath>", t)}
            incs = [os.path.normpath(os.path.join(d, x.strip().replace("\\", "/"))) for x in one("IncludePath").split(";") if x.strip()]
            return srcs or None, [x for x in re.split(r"[,\s]+", one("Define")) if x], [i for i in incs if os.path.isdir(i) and i.startswith(proj)]
    return None, [], []


def _make_vars(text):
    """Simple variables of a Makefile (NAME = value, NAME := value, NAME += more): what a source list may name."""
    v = {}
    for m in re.finditer(r"^([A-Za-z_]\w*)[ \t]*([:+?]?)=(.*)$", text, re.M):
        n, op, val = m.group(1), m.group(2), m.group(3).split("#")[0].strip()
        v[n] = (v.get(n, "") + " " + val).strip() if op == "+" else val
    return v


def _expand(tok, v):
    for _ in range(4):
        n = re.sub(r"\$[({]([A-Za-z_]\w*)[)}]", lambda m: v.get(m.group(1), m.group(0)), tok)
        if n == tok: break
        tok = n
    return tok


def source_list(proj, keil=True):
    """The source list the project itself states, or None: {"kind": ..., "paths": set of absolute normalised paths, "names": set of file names for entries that name a variable this tool
    cannot expand, "patterns": [glob, ...] for wildcards}. A Makefile's C_SOURCES and CPP_SOURCES (paths relative to the Makefile's folder, simple variables expanded) or the
    first target of a Keil project (paths relative to the project file). Matching is by path: two files of one name in different folders are two files."""
    mk = os.path.join(proj, "Makefile")
    if os.path.exists(mk):
        t = open(mk, errors="replace").read().replace("\\\n", " ")
        v = _make_vars(t)
        if "C_SOURCES" in v:
            L = {"kind": "Makefile C_SOURCES", "paths": set(), "names": set(), "patterns": []}
            body = re.sub(r"\$\(wildcard\s+([^)]*)\)", r"\1", _expand(v["C_SOURCES"] + " " + v.get("CPP_SOURCES", ""), v))
            for tok in body.split():
                if "$" in tok:
                    if "$" not in os.path.basename(tok): L["names"].add(os.path.basename(tok))
                elif any(c in tok for c in "*?["): L["patterns"].append(os.path.normpath(os.path.join(proj, tok)))
                else: L["paths"].add(os.path.normpath(os.path.join(proj, tok)))
            return L
    for d, dirs, files in os.walk(proj if keil else os.devnull):
        dirs[:] = sorted(x for x in dirs if x not in (".git", "Drivers", "Middlewares"))
        for f in sorted(files):
            if not f.endswith(".uvprojx"): continue
            t = open(os.path.join(d, f), errors="replace").read()
            t = (re.search(r"<Target>.*?</Target>", t, re.S) or [t])[0]
            ps = re.findall(r"<FilePath>([^<]+\.(?:[cC]|cpp|cc|cxx))</FilePath>", t)
            if ps: return {"kind": "Keil project", "paths": {os.path.normpath(os.path.join(d, x.strip().replace("\\", "/"))) for x in ps}, "names": set(), "patterns": []}
    return None


def in_source_list(spec, path):
    import fnmatch
    n = os.path.normpath(path)
    return n in spec["paths"] or os.path.basename(n) in spec["names"] or any(fnmatch.fnmatch(n, g) for g in spec["patterns"])


def _fatfs_option_used(proj, s):
    """FatFs ships an option file per code page plus syscall.c; ffconf.h says which the project compiles."""
    conf = ""
    for d, dirs, files in os.walk(proj):
        dirs[:] = [x for x in dirs if x not in SKIP_DIRS]
        if "ffconf.h" in files: conf = open(os.path.join(d, "ffconf.h"), errors="replace").read(); break
    val = lambda n, dflt: int((re.search(r"^\s*#define\s+_?(?:FF_)?" + n + r"\s+\(?(\d+)", conf, re.M) or [0, dflt])[1])
    b = os.path.basename(s)
    if b == "syscall.c": return val("FS_REENTRANT", 0) != 0 or val("USE_LFN", 0) == 3
    if val("USE_LFN", 0) == 0: return False
    cp = val("CODE_PAGE", 850)
    return b == (f"cc{cp}.c" if cp in (932, 936, 949, 950) else "ccsbcs.c") or b == "unicode.c" and False


def _project_file(proj):
    """(set of source basenames the project builds or None, list of defines) from a CubeMX Makefile or a CubeIDE .cproject."""
    mk = os.path.join(proj, "Makefile")
    if os.path.exists(mk):
        t = open(mk, errors="replace").read().replace("\\\n", " ")
        m = re.search(r"^C_SOURCES\s*=(.*)$", t, re.M); d = re.search(r"^C_DEFS\s*=(.*)$", t, re.M)
        cp = re.search(r"^CPP_SOURCES\s*=(.*)$", t, re.M)            # CubeMX writes C++ files under their own variable
        if m: return {os.path.basename(x) for x in m.group(1).split() + (cp.group(1).split() if cp else [])}, re.findall(r"-D(\w+)", d.group(1)) if d else []
    for d, dirs, files in os.walk(proj):
        dirs[:] = [x for x in dirs if x not in SKIP_DIRS]
        if ".cproject" in files:
            t = open(os.path.join(d, ".cproject"), errors="replace").read()
            defs = []
            for blk in re.findall(r'<option[^>]*superClass="[^"]*\.definedsymbols"[^>]*>(.*?)</option>', t, re.S):
                for v in re.findall(r'value="([^"=]+)(?:=[^"]*)?"', blk):
                    if v not in defs: defs.append(v)
            return None, defs
    return None, []


def cxx_flags(proj):
    """Flags for the project's C++ files: what STM32CubeIDE passes (-std=gnu++14 -fno-exceptions -fno-rtti -fno-threadsafe-statics), with the language standard the project file
    names in place of the default, and a switch the project turns back on (-fexceptions, -frtti) left on. The project file is a Makefile, CMakeLists.txt or cmake/*.cmake,
    a CubeIDE .cproject or a Keil .uvprojx; the first standard found is used."""
    texts = []
    for d, dirs, files in os.walk(proj):
        dirs[:] = [x for x in dirs if x not in SKIP_DIRS and x not in ("Drivers", "Middlewares", ".git")]
        for f in files:
            if f in ("Makefile", "CMakeLists.txt", ".cproject") or f.endswith((".cmake", ".uvprojx")):
                try: texts.append(open(os.path.join(d, f), errors="replace").read())
                except OSError: pass
    t = "\n".join(texts)
    flags = list(CXX_DEFAULT)
    std = re.search(r"-std=((?:gnu|c)\+\+\w+)", t) or re.search(r"dialect\.std[^\n]*?value\.(?:gnu)?(?:xx|\+\+)?(\d\d)\b", t)
    cm = re.search(r"CMAKE_CXX_STANDARD\s+(\d\d)", t)
    if std: flags[0] = "-std=" + (std.group(1) if std.group(1)[0] in "gc" else "gnu++" + std.group(1))
    elif cm: flags[0] = "-std=gnu++" + cm.group(1)
    for on, off in (("-fexceptions", "-fno-exceptions"), ("-frtti", "-fno-rtti"), ("-fthreadsafe-statics", "-fno-threadsafe-statics")):
        if re.search(r"(?<![\w-])" + re.escape(on) + r"\b", t) and off in flags: flags.remove(off)
    return flags


def layer_claims(board, pins):
    """The pins the layer itself wires for each feature on this board (check_claims.py), and every mapped GPIO that lands on one of them."""
    r = subprocess.run([sys.executable, os.path.join(LAYER, "check_claims.py"), board], capture_output=True, text=True)
    claims = {}
    for m in re.finditer(r"^  (\S+)\s+pins ((?:P[AB]\d+ ?)+)", r.stdout, re.M): claims[m.group(1)] = m.group(2).split()
    owner = {p: f for f, ps in claims.items() for p in ps}
    clashes = [{"st_pin": x["st_pin"], "ti_pin": x["ti_pin"], "feature": owner[x["ti_pin"]]} for x in pins["mapped"] if x.get("ti_fn") == "GPIO" and x["ti_pin"] in owner]
    return claims, clashes


def console_uart(pj):
    """The ST UART the program prints on, read from its own code, or None. The pin step puts that one on the probe's serial pins.
    Evidence, strongest first: a printf retarget that names a handle, HAL_UART_Transmit calls on a handle, a handle passed to the program's own functions."""
    inst, score = {}, {}
    texts = []
    for s in pj.get("srcs", []):
        try: texts.append(strip_comments(open(s, errors="replace").read()))
        except OSError: pass
    for t in texts:
        for h, i in re.findall(r"\b(\w+)\.Instance\s*=\s*((?:LPUART|USART|UART)\d+)\s*;", t): inst[h] = i
    for t in texts:
        retarget = bool(re.search(r"\b(__io_putchar|_write|fputc)\s*\(", t))
        for h in inst:
            n = 3 * len(re.findall(r"HAL_UART_Transmit\w*\(\s*&" + h + r"\b", t))
            n += len(re.findall(r"(?<!HAL_UART_Init)(?<!HAL_UART_DeInit)(?<!HAL_UART_IRQHandler)(?<!HAL_UART_Receive)(?<!HAL_UART_Receive_IT)(?<!HAL_UART_Receive_DMA)\(\s*&" + h + r"\b", t))
            if retarget and re.search(r"&" + h + r"\b", t): n += 100
            score[h] = score.get(h, 0) + n
    best = sorted(score.items(), key=lambda kv: -kv[1])
    if not best or best[0][1] == 0 or (len(best) > 1 and best[0][1] == best[1][1]): return None
    return inst[best[0][0]]


def shared_instances(pj, routes=None, tim_routes=None):
    """What the project's UART, I2C, SPI and timer instances get on the board.
    Without routes (the UNICOMM chips and the small boards) the layer keys a UART, I2C or SPI by kind, so a project that opens two gets one: the second
    Init takes the block and the first handle's interrupt transfers never finish (found on the LP-MSPM0G3519 with USART1 and USART2, 2026-12-09).
    With routes (the pin step's list) each routed instance has its own block; an instance the pin step could not place is listed as unrouted."""
    ips = sorted({v for k, v in pj.get("props", {}).items() if re.match(r"Mcu\.IP\d+$", k)})
    out = []
    for kind, rx in (("UART", r"^(USART|UART|LPUART)\d+$"), ("I2C", r"^I2C\d+$"), ("SPI", r"^SPI\d+$")):
        got = [i for i in ips if re.match(rx, i)]
        if routes is not None:
            lost = [i for i in got if i not in {r["st"] for r in routes}]
            if lost: out.append({"kind": kind, "instances": lost, "unrouted": True})
        elif len(got) > 1: out.append({"kind": kind, "instances": got})
    tims = [i for i in ips if re.match(r"^TIM\d+$", i)]
    if tim_routes is not None:                          # with timer routes each ST timer of the project has a chip timer of its own; one the pin step could not place is listed
        lost = [i for i in tims if i not in {r["st"] for r in tim_routes}]
        if lost: out.append({"kind": "timer", "instances": lost, "unrouted": True})
    elif len(tims) > 1: out.append({"kind": "timer", "instances": tims})
    return out


# ------------------------------------------------------------------ 3 check pass: every error of every file
ERR = re.compile(r"^(?P<file>[^:\n]+):(?P<line>\d+):(?:(?P<col>\d+):)? (?P<sev>fatal error|error): (?P<msg>.*)$")
NOTE_MACRO = re.compile(r"^(?P<file>[^:\n]+):(?P<line>\d+):\d+: note: expanded from macro '(?P<name>\w+)'$")

def sysconfig(sdk, syscfg, gen):
    import glob
    sc = os.environ.get("FRL_SYSCONFIG_DIR") or sorted(glob.glob("/Applications/ti/sysconfig_1.2*"))[-1]
    os.makedirs(gen, exist_ok=True)
    r = subprocess.run([sc + "/nodejs/node", sc + "/dist/cli.js", "--product", sdk + "/.metadata/product.json", "--quiet", "--output", gen, syscfg], capture_output=True, text=True)
    if r.returncode: raise Stop("pins", "SysConfig refused the generated file: " + (r.stdout + r.stderr).strip().splitlines()[-1][:300])

def rtos_incs(pj, sdk):
    """The include folders build_rtos.sh adds for a CMSIS-RTOS project, in its order, with the project's own wrapper in ST's place."""
    if not pj.get("rtos_wrap"): return []
    mwl = os.path.join(LAYER, "..", "st_middleware", "freertos")
    fr = pj["freertos_dir"]
    k = sdk + "/kernel/freertos/Source"
    wi = [mwl + "/include", fr + "/Source/CMSIS_RTOS"] if pj["rtos_wrap"] == "v1" else [mwl + "/include/port_only", fr + "/Source/CMSIS_RTOS_V2"]
    return [*wi, k + "/include", k + "/portable/TI_ARM_CLANG/ARM_CM0", mwl]

CHECK_WARN = ["-Wall", "-Wno-unused-function"]      # the warning flags of build.sh: a warning the compiler makes an error there (-Wint-conversion, -Wincompatible-pointer-types) stops the check too

WARN = re.compile(r"^(?P<file>[^:\n]+):(?P<line>\d+):(?:\d+:)? warning: (?P<msg>.*implicit.*function.*|call to undeclared function.*)$")

def write_overlay(out, subst):
    """clang's virtual file system overlay that shows each patched copy at its original's path ({original: copy}), so a quoted include of a neighbouring file finds the
    patched one too. Written to <out>/try/overlay.json; returns the path. Joined to its option (-ivfsoverlay<file>) it is one argument for build.sh to pass on."""
    roots = {}
    for orig, cp in subst.items(): roots.setdefault(os.path.dirname(orig), []).append({"name": os.path.basename(orig), "type": "file", "external-contents": cp})
    os.makedirs(os.path.join(out, "try"), exist_ok=True)
    ov = os.path.join(out, "try", "overlay.json")
    json.dump({"version": 0, "roots": [{"name": d, "type": "directory", "contents": c} for d, c in roots.items()]}, open(ov, "w"))
    return ov


def check(pj, sdk, cc, board, out, extra_inc, subst=None, tag="", own=None):
    """subst: {original file: patched copy}, compiled in place of the original (the report names the original). tag keeps a second pass's objects apart.
    own: the (file, line) pairs the first pass found to be the project's own bug (the ST side rejects them too), for the second pass over patched copies."""
    import fwd_headers
    gen, fwd, objd = os.path.join(out, "check", "gen"), os.path.join(out, "check", "fwd"), os.path.join(out, "check", "obj" + tag)
    os.makedirs(objd, exist_ok=True)
    fwd_headers.write(fwd, sorted({os.path.dirname(s) for s in pj["srcs"]} | set(pj["incs"])), None, None)
    small = {"mspm0l1306": ["-DFR_SMALL=1", "-DFR_BOARD_L1306=1"], "mspm0c1104": ["-DFR_SMALL=1", "-DFR_BOARD_C1104=1", "-DFR_TINY=1"]}.get(board, [])
    cf = ["-O0", *ARCH, "@" + gen + "/device.opt", "-I" + gen, "-I" + LAYER, "-I" + LAYER + "/include", "-include", LAYER + "/stm32_hal_mspm0.h",
          "-I" + sdk + "/source/third_party/CMSIS/Core/Include", "-I" + sdk + "/source", *CHECK_WARN, "-Wno-error=implicit-function-declaration", "-ferror-limit=0",
          *small, *["-D" + d for d in pj["defs"]], "-DFR_ST_PINMAP", "-DFR_ST_PINMAP_LABELS", *["-I" + i for i in extra_inc], *["-I" + i for i in pj["incs"]], "-I" + fwd, *["-I" + i for i in rtos_incs(pj, sdk)]]
    subst = subst or {}
    if subst: cf = ["-ivfsoverlay" + write_overlay(out, subst)] + cf      # patched copies show at the originals' paths (headers too); messages name the copy, read back as the original
    res = []
    for k, f in enumerate(pj["srcs"]):
        obj = os.path.join(objd, f"a{k}.o")
        r = subprocess.run([cc + "/bin/tiarmclang", *cf, *(pj.get("cxxflags", []) if f.endswith(CPP_EXT) else []), "-I" + os.path.dirname(f), "-c", f, "-o", obj], capture_output=True, text=True)
        if subst: r.stderr = r.stderr.replace(os.path.join(out, "try") + os.sep, pj["proj"] + os.sep)
        errs, soft = [], []
        relf = lambda p: os.path.relpath(p, pj["proj"]) if p.startswith(pj["proj"]) else p
        for line in r.stderr.splitlines():
            nm = NOTE_MACRO.match(line)
            if nm:          # the error above was inside a macro: the last of its notes is the definition that holds the token (the outermost macro comes first)
                if errs: errs[-1]["macro"] = {"abs": nm.group("file"), "line": int(nm.group("line")), "name": nm.group("name")}
                continue
            w = WARN.match(line)
            if w:      # a call with no declaration in scope: the project's GCC accepted it with a warning. An ST name is a missing layer call; any other is the project's own
                n = re.search(r"'([^']+)'", w.group("msg")); n = n.group(1) if n else "?"
                rec = {"file": relf(w.group("file")), "line": int(w.group("line")), "msg": f"implicit declaration of function '{n}'", "abs": w.group("file"), "name": n}
                (errs if re.match(r"(__)?(HAL|LL|BSP)_", n) else soft).append(rec)
                continue
            m = ERR.match(line)
            if m: errs.append({"file": os.path.relpath(m.group("file"), pj["proj"]) if m.group("file").startswith(pj["proj"]) else m.group("file"),
                               "line": int(m.group("line")), "msg": m.group("msg"), "abs": m.group("file"), "col": int(m.group("col") or 0)})
        if r.returncode and not errs: errs.append({"file": os.path.relpath(f, pj["proj"]), "line": 0, "msg": (r.stderr.strip().splitlines() or ["compiler failed"])[-1][:200], "abs": f})
        ok = r.returncode == 0 and not errs
        res.append({"file": f, "obj": obj if ok else None, "errors": errs, "soft": soft, "linkage": cxx_linkage(cc, obj) if ok and f.endswith(CPP_EXT) else []})
    seen = set()                                    # an error inside a header comes back for every file that includes it: it is one line to change
    for c in res:
        for e in c["errors"]:
            k = (e["abs"], e["line"], e["msg"]); e["repeat"] = k in seen and e["abs"] != c["file"]; seen.add(k)
            h = held_by(pj, e)
            if h: e["held"] = h
    if own is None: st_side(pj, res)
    else:
        for c in res:
            for e in c["errors"]:
                if (e["abs"], e["line"]) in own: e["own_bug"] = True
    return res


def st_includes(pj):
    """Every folder under the project that holds a header, as st_build gathers them for the ST-side compile (templates left out)."""
    if "st_incs" not in pj:
        incs = set()
        for d, dirs, files in os.walk(pj["proj"]):
            dirs[:] = [x for x in dirs if x not in SKIP_DIRS]
            if re.search(r"/(Templates?|RTOS/Template)(/|$)", d.replace(os.sep, "/")): dirs[:] = []; continue
            if any(f.endswith(HDR_EXT) for f in files): incs.add(d)
        pj["st_incs"] = sorted(incs)
    return pj["st_incs"]


ST_ERR = re.compile(r"^(?P<file>[^:\n]+):(?P<line>\d+):\d+: (?P<fatal>fatal )?error:", re.M)
ST_CHECKED = ("null", "libc")       # the causes that can be the project's own mistake: a line the ST side rejects too is not a change for the port

def st_side(pj, chk):
    """Asks the ST-side compiler (arm-none-eabi-gcc of the ST toolchain; from GCC 14 on -Wint-conversion is an error) about each file that has a message the project itself could cause (NULL
    passed as an integer, a C library name with no header). Sets e["st_side"] to 'rejects' (the same line is an error there too), 'accepts', or 'unknown' (no ST compiler installed, or the compile
    stopped on a missing header before it reached the line), and e["own_bug"] on a rejected line: the project's own code does not compile on the ST side either."""
    import verdict
    gcc = shutil.which("arm-none-eabi-gcc")
    cpu = ST_CPU.get(pj.get("family"))
    for c in chk:
        cand = [e for e in c["errors"] if verdict.cause(e["msg"]) in ST_CHECKED and not e.get("held")]
        if not cand: continue
        lines, fatal = set(), True
        if gcc and cpu:
            cpp = c["file"].endswith(CPP_EXT)
            tool = shutil.which("arm-none-eabi-g++") if cpp else gcc
            if tool:
                if "st_gcc" not in pj: pj["st_gcc"] = subprocess.run([gcc, "-dumpversion"], capture_output=True, text=True).stdout.strip()
                fpu = ["-mfpu=" + ST_FPU[pj["family"]], "-mfloat-abi=hard"] if pj["family"] in ST_FPU else []
                cmd = [tool, "-fsyntax-only", "-mcpu=" + cpu, "-mthumb", *fpu, "-O0", "-Wno-error=implicit-function-declaration", *(pj.get("cxxflags", []) if cpp else []), *["-D" + d for d in pj["defs"]],
                       *["-I" + i for i in st_includes(pj)], c["file"]]
                try: r = subprocess.run(cmd, capture_output=True, text=True, timeout=120, cwd=pj["proj"])
                except (subprocess.TimeoutExpired, OSError): r = None
                if r is not None:
                    found = list(ST_ERR.finditer(r.stderr))
                    lines = {(m.group("file"), int(m.group("line"))) for m in found}
                    fatal = any(m.group("fatal") for m in found)
        for e in cand:
            e["st_side"] = "rejects" if (e["abs"], e["line"]) in lines else "unknown" if fatal else "accepts"
            if e["st_side"] == "rejects": e["own_bug"] = True


def held_by(pj, e):
    """The middleware a 'header not found' error belongs to when the project folder does not carry its sources: the CubeMX file enables it (pj["mw_missing"]), or the header is the middleware's
    own and the folder has none of its files (pj["mw_inferred"]). None otherwise."""
    m = re.match(r"'([^']+)' file not found", e["msg"])
    if not m: return None
    hit = next((mw for mw in pj.get("mw_missing", []) if MW_HEADER[mw].search(m.group(1))), None)
    if hit: return hit
    for mw, rx in MW_INFERRED.items():
        if rx.search(m.group(1)) and mw not in pj.get("mw_present", set()):
            if "mw_present" not in pj: pj["mw_present"] = _mw_present(pj)
            if mw in pj["mw_present"]: continue
            if mw not in pj.setdefault("mw_inferred", []): pj["mw_inferred"].append(mw)
            return mw
    return None


def _mw_present(pj):
    """The middleware whose marker file (FreeRTOS.h, usbd_core.h, ff.h, usbpd_core.h) is somewhere under the project folder."""
    want = {mw: MW_FILE[mw] for mw in MW_INFERRED}
    found = set()
    for d, dirs, files in os.walk(pj["proj"]):
        dirs[:] = [x for x in dirs if x not in SKIP_DIRS]
        found |= {mw for mw, f in want.items() if f in files}
    return found


MANGLED = re.compile(r"^_Z(\d+)(.*)$")
CALLED_BY_C_NAME = re.compile(r"^((?:__)?(?:HAL|LL|BSP)_\w+|\w+_IRQHandler|\w+_Handler)$")

def cxx_linkage(cc, obj):
    """Names a C++ object defines with C++ linkage that ST's start-up file or the layer reaches by the C name (HAL_UART_RxCpltCallback, USART2_IRQHandler): the weak C definition stays in
    force and the project's function is never called. GCC and ST's HAL do the same; the fix is extern "C" on the definition."""
    out = []
    for l in subprocess.run([cc + "/bin/tiarmnm", "--defined-only", obj], capture_output=True, text=True).stdout.splitlines():
        parts = l.split()
        if len(parts) < 3 or parts[1] not in "TtWw": continue
        m = MANGLED.match(parts[-1])
        if not m: continue
        n = int(m.group(1)); name = m.group(2)[:n]
        if len(name) == n and CALLED_BY_C_NAME.match(name): out.append(name)
    return sorted(set(out))


def error_lines(chk, extra=()):
    """The distinct source lines (file, line) the compiler stopped on: what a person changes. A header error that comes back for every file that includes it is one line, and so are two
    messages on one line. Errors held by middleware that the repository does not carry are not lines of the project and are left out (held_lines); a line where the ST compiler
    stops too is the project's own bug and is counted apart (own_bug_lines)."""
    return {(e["abs"], e["line"]) for c in chk or [] for e in c["errors"] if not e.get("held") and not e.get("own_bug")} | {(e["abs"], e["line"]) for e in extra if not e.get("held")}


def held_lines(chk):
    return {(e["abs"], e["line"]) for c in chk or [] for e in c["errors"] if e.get("held")}


def own_bug_lines(chk):
    return {(e["abs"], e["line"]) for c in chk or [] for e in c["errors"] if e.get("own_bug") and not e.get("held")}


def n_messages(chk, extra=()):
    """Compiler messages, not counting an error that comes back from a header for each includer, and not the held ones."""
    return sum(1 for c in chk or [] for e in c["errors"] if not e.get("repeat") and not e.get("held") and not e.get("own_bug")) + sum(1 for e in extra if not e.get("held"))


def n_errors(chk, extra=()):
    return len(error_lines(chk, extra))


def hint(msg):
    import verdict
    if verdict.cause(msg) == "null": return "a pointer (NULL) where an integer goes: an error in current GCC and Clang, a warning in older GCC"
    if verdict.cause(msg) == "libc": return "a C library name used without its header: ST's toolchain pulls the declaration in through other headers, TI's does not; add the #include"
    if verdict.cause(msg) == "collision": return "the project declares a name that the layer or TI's library declares differently"
    if re.search(r"no member named '(\w+)' in '(?:struct )?(\w*_TypeDef|fr_\w+)'", msg): return "direct ST register access with no counterpart on this chip (REGISTERS.md): replace with the HAL or LL call"
    if "implicit declaration of function" in msg:
        n = re.search(r"'([^']+)'", msg).group(1)
        if re.match(r"(__)?(HAL|LL|BSP)_", n): return "ST call the layer does not have yet"
        return "function with no declaration in scope: a missing #include in the project (ST's headers pulled it in by accident) or a C library call"
    if "file not found" in msg: return "header not in the project and not provided by the layer"
    if "undeclared identifier" in msg:
        n = re.search(r"'([^']+)'", msg)
        if n and re.match(r"[a-z]", n.group(1)): return "no declaration in scope: a missing #include, or a C library name TI's library does not declare (C only warns about this, C++ stops)"
        return "name the layer does not define"
    return ""


# ------------------------------------------------------------------ calls: carried, stand-in, missing
KICK_SOURCES = ("selftest.c", "system_busy.c", "kick_tires.c")
CALL = re.compile(r"\b((?:__)?(?:HAL|LL|BSP)_[A-Za-z0-9_]+)\s*\(")

def strip_comments(t):
    return re.sub(r"//[^\n]*|/\*.*?\*/|\"(?:\\.|[^\"\\])*\"", lambda m: " " if not m.group(0).startswith('"') else '""', t, flags=re.S)

def used_calls(pj):
    used = {}
    for f in pj["srcs"]:
        t = strip_comments(open(f, errors="replace").read())
        for ln, line in enumerate(t.split("\n"), 1):
            for n in CALL.findall(line): used.setdefault(n, []).append((os.path.relpath(f, pj["proj"]), ln))
    return used

_HDR_CACHE = {}
def header_kind(name):
    """How a name with no linked body is defined in the layer's headers: 'no-effect' (macro or inline that does nothing or only returns OK or 0),
    'error' (only returns HAL_ERROR), 'real' (anything else), or None (not found)."""
    if not _HDR_CACHE:
        txt = []
        for d in (LAYER, os.path.join(LAYER, "include")):
            for f in sorted(os.listdir(d)):
                if f.endswith((".h", ".inc")): txt.append(open(os.path.join(d, f), errors="replace").read())
        _HDR_CACHE["t"] = "\n".join(txt).replace("\\\n", " ")
    t = _HDR_CACHE["t"]
    bodies = [m.group(1) for m in re.finditer(r"^[ \t]*#[ \t]*define[ \t]+" + re.escape(name) + r"\([^)]*\)[ \t]*(.*)$", t, re.M)]
    bodies += [m.group(1) for m in re.finditer(r"\b" + re.escape(name) + r"\s*\([^;{)]*\)\s*\{([^{}]*)\}", t)]
    if not bodies: return None
    kinds = set()
    for body in bodies:
        b = re.sub(r"/\*.*?\*/", "", body)
        b = re.sub(r"\(void\)\s*\(?[\w>.\-]*\)?\s*[;,]?", "", b) if "(void)0" not in b.replace(" ", "") else "(void)0"
        b = re.sub(r"[\s();]|do\{\}while0|\{\}", "", b.replace(" ", ""))
        if re.fullmatch(r"(return)?(HAL_ERROR|1u?)", b): kinds.add("error")
        elif re.fullmatch(r"(return)?(HAL_OK|0u?|0U|void0)?", b): kinds.add("no-effect")
        else: kinds.add("real")
    # the generated name headers define a name only when nothing else did (#ifndef), so a real definition anywhere wins
    return "real" if "real" in kinds else "error" if "error" in kinds else "no-effect"

def proven_calls():
    """Names in the call table (docs/porting/stm32-hal.md) whose row says **works** (a board run checked it)."""
    works = set()
    try: t = open(os.path.join(REPO, "docs", "porting", "stm32-hal.md"), errors="replace").read()
    except OSError: return works
    for row in t.splitlines():
        c = row.split("|")
        if len(c) < 6 or "**works**" not in c[5]: continue
        for grp in re.findall(r"`([^`]+)`", c[2]):
            for m in re.finditer(r"(\w+?)_?\(([^)]*)\)|(\w+)", grp):
                if m.group(3): works.add(m.group(3))
                else:
                    pre = m.group(1)
                    for s in m.group(2).split(","): works.add((pre + "_" + s.strip()).replace("__", "_").replace("_*", ""))
    for f in KICK_SOURCES:                               # the kick-the-tires images pass on three boards (logs/<board>/kick-*): a call they make outside any build-option block has run on a board
        try: t = open(os.path.join(LAYER, "test", f), errors="replace").read()
        except OSError: continue
        works.update(CALL.findall(_unconditional(re.sub(r"/\*.*?\*/|//[^\n]*", " ", t, flags=re.S))))
    return works

def _unconditional(text):
    """The lines of a C source outside every #if, #ifdef and #ifndef block: what each build of the file compiles whatever its options.
    A call inside a build-option block is left out, because the image that passed on a board may not have compiled it."""
    out, depth = [], 0
    for l in text.splitlines():
        d = re.match(r"\s*#\s*(if|ifdef|ifndef|endif)\b", l)
        if d: depth += -1 if d.group(1) == "endif" else 1; continue
        if depth <= 0: out.append(l)
    return "\n".join(out)

# What a stand-in costs the program, for the ones the three applications met (read from the layer's bodies; add a line when a report shows a new one).
STANDIN_MEANS = {
    "HAL_SYSCFG_EnableVREFBUF": "this table is read from a layer built without the VREFBUF code; build.sh adds it when the program calls the name, and then scale 1 on an STM32G4 source (2.5 V) turns the chip's 2.5 V reference on for every ADC conversion, while the 2.048 V and 2.9 V scales return HAL_ERROR and the ADC stays on VDDA",
    "HAL_SYSCFG_VREFBUF_VoltageScalingConfig": "as the enable: the scale is kept once the VREFBUF code is built, and only scale 1 (2.5 V on an STM32G4) lets the enable succeed",
    "HAL_SYSCFG_VREFBUF_HighImpedanceConfig": "as the enable: once the VREFBUF code is built, ENABLE switches the ADC to the VREF+ pad (an outside reference) and DISABLE to the internal one",
    "HAL_SYSCFG_DisableVREFBUF": "as the enable: once the VREFBUF code is built it turns the reference off and returns the ADC to VDDA",
    "HAL_SYSCFG_VREFBUF_TrimmingConfig": "does nothing; the chip's reference is trimmed at the factory",
    "HAL_RCCEx_EnableMSIPLLMode": "the clock keeps the SYSOSC factory accuracy instead of the crystal's; it matters when the program relies on crystal-class MSI accuracy for a UART baud rate or a time base",
    "HAL_RCCEx_DisableMSIPLLMode": "the clock was never locked to the crystal",
    "HAL_TIM_ConfigClockSource": "the timer always counts the chip clock; it matters only when the program asks for an external clock or another timer as the source",
    "__HAL_UART_GET_FLAG": "every flag reads as 0, so an overrun or a received byte is never seen through this macro",
    "__HAL_UART_CLEAR_OREFLAG": "nothing is cleared; the layer has no code that reports or clears a receive overrun, and no board run has checked a receive call after one",
    "__HAL_UART_CLEAR_FLAG": "nothing is cleared",
}


# A carried call that does only part of what ST's does: the report says which part (read from the layer's bodies and REGISTERS.md).
PARTIAL_MEANS = {
    "HAL_TIMEx_MasterConfigSynchronization": "the choice is kept and becomes a chip event only when an ADC names this timer as its trigger (UPDATE, OC1, OCxREF); RESET, ENABLE, ENCODER_CLK, OC5REF and OC6REF give HAL_ERROR at the ADC start; a second timer is never started by it",
    "HAL_SYSCFG_EnableVREFBUF": "scale 1 on an STM32G4 source (2.5 V) turns the chip's 2.5 V reference on and every ADC conversion reads it (the DAC on the G3507 and G3519 takes the VREF+ pad the block drives); the 2.048 V and 2.9 V scales, and a source that is not an STM32G4, return HAL_ERROR and the ADC stays on VDDA (the chip has no such voltage); the VREF+ pad needs its decoupling capacitor",
    "HAL_SYSCFG_VREFBUF_VoltageScalingConfig": "kept; only scale 1 (2.5 V on an STM32G4) lets the enable succeed",
    "HAL_SYSCFG_VREFBUF_HighImpedanceConfig": "ENABLE switches the internal reference off and the ADC reads the VREF+ pad (an outside reference there, VREF- on ground); DISABLE returns to the internal one; a constant ENABLE on the C1104, which has no VREF+ pad, stops at the compiler",
    "HAL_SYSCFG_DisableVREFBUF": "turns the reference off and returns every ADC conversion (and the DAC) to VDDA",
    "HAL_TIMEx_ConfigBreakDeadTime": "dead time, break, off-state, lock and the callback are built on the advanced timer (TIMA); the break input needs its pad, from the pin map (BKIN) or -DFR_BREAK_FAULT_N, and the filter length only approximates ST's; Break2 needs -DFR_BREAK2_FAULT_N; the lock is the layer's own (a register written directly is not locked); a timer with no fault block (the other timers, the L1306) returns HAL_ERROR for any of these; the default CubeMX call (all off, dead time 0) returns HAL_OK",
    "HAL_TIMEx_PWMN_Start": "the complementary output exists on the advanced timer only; the pin map routes CHxN to the channel's CCPn_CMPL pad and OCNPolarity LOW inverts that pad after the dead band; without a CHxN pad in the pin map, LOW returns HAL_ERROR and HIGH needs the pad placed by the program",
    "HAL_TIMEx_OCN_Start": "the complementary output exists on the advanced timer only; the pin map routes CHxN to the channel's CCPn_CMPL pad and OCNPolarity LOW inverts that pad after the dead band; without a CHxN pad in the pin map, LOW returns HAL_ERROR and HIGH needs the pad placed by the program",
    "HAL_TIM_Encoder_Init": "quadrature counting runs on a chip timer that has the QEI block (TIMG8 to TIMG11), mapped from the ST timer only where the pin map or the fixed timer map reaches one; HAL_ERROR on a chip without one (the LP-MSPM0G5187), for a filter, a prescaler, an indirect input selection or a period over 65535; the chip counts two edges of the pair's four per step in the mode it is set to and the counts per cycle are not measured",
    "HAL_TIM_Encoder_Start": "starts the QEI timer; the channel must be 1, 2 or both, and the count and direction are read through the usual counter calls",
    "HAL_TIM_Encoder_Start_IT": "starts the QEI timer with its zero and load interrupts for the update callback; no update callback on TIMG8 of the LP-MSPM0G3507 and LP-MSPM0G3519 (that vector belongs to the low-power timer)",
    "HAL_ADCEx_InjectedConfigChannel": "an injected rank takes one of the top four conversion memories on the second sample timer; HAL_ERROR for more than four ranks, an offset, discontinuous or queued mode, oversampling, auto-injection or a differential input, and always on the LP-MSPM0G5187; one converter means a timer-started injected group blocks the regular start calls until it is stopped",
    "HAL_ADCEx_InjectedStart": "runs the injected group once on the software trigger and then puts the regular sequence back; a regular conversion in progress is waited for, not cut",
    "HAL_ADCEx_InjectedStart_IT": "as the start call, with the callback when the last injected memory loads; with a timer trigger it starts one injected sequence per timer event and HAL_ERROR when the regular group is timer-started or busy",
}


def classify(pj, used, chk, layer_objs, cc):
    import stubscan, regscan
    scan = stubscan.scan(cc, layer_objs) if layer_objs else {"error": [], "noop": [], "absent": [], "ok0": []}
    nm = lambda objs, flag: {l.split()[-1] for l in subprocess.run([cc + "/bin/tiarmnm", flag, *objs], capture_output=True, text=True).stdout.splitlines() if l.strip() and not l.endswith(":")} if objs else set()
    layer_def = nm(layer_objs, "--defined-only")
    app_def = nm([c["obj"] for c in chk if c["obj"]], "--defined-only")
    missing = set()
    for c in chk:
        for e in c["errors"]:
            m = re.search(r"implicit declaration of function '([^']+)'", e["msg"])
            if m: missing.add(m.group(1))
    works = proven_calls()
    rows = []
    for n in sorted(used):
        if n in app_def: continue                       # the project's own callback or Msp function
        if n in missing: k, why = "missing", "the layer has no such call"
        elif n in scan["absent"]: k, why = "stand-in", "the chip has no such peripheral: returns an error or does nothing"
        elif n in scan["error"]: k, why = "stand-in", "returns HAL_ERROR"
        elif n in scan["noop"]: k, why = "stand-in", "does nothing"
        elif n in scan["ok0"]: k, why = "stand-in", "returns HAL_OK and does nothing"
        elif n in layer_def: k, why = "carried", ""
        else:
            h = header_kind(n)
            if h == "no-effect": k, why = "stand-in", "accepted with no effect"
            elif h == "error": k, why = "stand-in", "returns HAL_ERROR"
            elif h == "real": k, why = "carried", "macro or inline"
            elif not layer_objs: k, why = "unknown", "no link: the build stopped before the layer was compiled"
            else: k, why = "carried", "macro or inline (definition not located by the report)"
        harmless = k == "stand-in" and bool(regscan.HARMLESS.match(n))
        if k == "stand-in" and n in STANDIN_MEANS: why += ": " + STANDIN_MEANS[n]
        if k == "carried" and n in PARTIAL_MEANS: why = "in part: " + PARTIAL_MEANS[n]
        rows.append({"call": n, "class": k, "why": why, "harmless": harmless, "ran_on_a_board": n in works, "uses": len(used[n]), "first": "%s:%d" % used[n][0]})
    return rows


# ------------------------------------------------------------------ clock
def clock_plan(pj, sdk, board, out):
    import ioc2ti
    req = ioc2ti.Ioc(pj["ioc"]).sysclk()
    if not req: return {"requested_hz": None, "note": "the .ioc names no system clock"}
    src = os.path.join(out, "check", "plan.c")
    open(src, "w").write('#include <stdint.h>\n#include <string.h>\n#include <stdio.h>\n#include "%s/stm32_clk_plan.inc"\n'
                         'int main(void){ static const char *kn[] = {"SYSOSC 32 MHz","SYSOSC 4 MHz","SYSPLL","LFCLK","HFXT"}; fr_hw_plan_t p; hw_plan(%uu, &p);\n'
                         ' printf("%%s|%%u|%%u|%%u\\n", kn[p.kind], (unsigned)p.mclk, (unsigned)p.ulp, (unsigned)FR_HW_MAX_HZ); return 0; }\n' % (LAYER, int(req)))
    exe = os.path.join(out, "check", "plan")
    r = subprocess.run(["cc", f"-D__{BOARDS[board]}__", "-I" + sdk + "/source", src, "-o", exe], capture_output=True, text=True)
    if r.returncode: return {"requested_hz": int(req), "note": "host planner did not build: " + r.stderr.strip().splitlines()[-1][:160]}
    kind, mclk, ulp, mx = subprocess.run([exe], capture_output=True, text=True).stdout.strip().split("|")
    return {"requested_hz": int(req), "source": kind, "cpu_hz": int(mclk), "bus_hz": int(ulp), "chip_max_hz": int(mx)}


# ------------------------------------------------------------------ sizes
def size_of(tool, image):
    r = subprocess.run([tool, image], capture_output=True, text=True).stdout.strip().splitlines()
    if len(r) < 2: return None
    v = r[-1].split()
    return {"text": int(v[0]), "data": int(v[1]), "bss": int(v[2]), "flash": int(v[0]) + int(v[1]), "ram": int(v[1]) + int(v[2])}

def _one_heap(srcs):
    """FreeRTOS ships heap_1..5.c and a project links one: the only one it has, else heap_4 (CubeMX's choice), else the highest."""
    heaps = sorted((s for s in srcs if re.match(r"heap_\d\.c$", os.path.basename(s))), key=os.path.basename)
    keep = next((h for h in heaps if os.path.basename(h) == "heap_4.c"), heaps[-1] if heaps else None)
    return [s for s in srcs if s not in heaps or s == keep]


def st_build(pj, out, opt):
    """Build the project as ST's tools would (arm-none-eabi-gcc, the project's own HAL and linker script) only to read its size."""
    gcc = shutil.which("arm-none-eabi-gcc")
    if not gcc: return {"note": "arm-none-eabi-gcc not installed: no ST build to compare with"}
    bd = os.path.join(out, "st-build"); os.makedirs(bd, exist_ok=True)
    mk = os.path.join(pj["proj"], "Makefile")
    if os.path.exists(mk) and "C_SOURCES" in open(mk, errors="replace").read():
        r = subprocess.run(["make", "-C", pj["proj"], "-j8", "BUILD_DIR=" + bd, f"OPT={opt} -Wno-error=implicit-function-declaration", "GCC_PATH=" + os.path.dirname(gcc)], capture_output=True, text=True)
        open(os.path.join(bd, "build.log"), "w").write(r.stdout + r.stderr)
        elfs = [f for f in os.listdir(bd) if f.endswith(".elf")]
        if r.returncode or not elfs: return {"note": "the project's own Makefile failed with arm-none-eabi-gcc (st-build/build.log): " + next((l for l in r.stderr.splitlines() if "rror" in l), "see log")[:200]}
        s = size_of(os.path.join(os.path.dirname(gcc), "arm-none-eabi-size"), os.path.join(bd, elfs[0]))
        if not s: return {"note": "arm-none-eabi-size printed nothing for the ST image"}
        s["how"] = f"the project's own Makefile, arm-none-eabi-gcc {opt}"
        return s
    cpu = ST_CPU.get(pj["family"])
    ld = next((l for l in pj["lds"] if "FLASH" in os.path.basename(l).upper()), pj["lds"][0] if pj["lds"] else None)
    if not cpu or not pj["startup"] or not ld: return {"note": "no start-up file or linker script for a GCC build in the project"}
    srcs, incs = [], set()
    for d, dirs, files in os.walk(pj["proj"]):
        dirs[:] = [x for x in dirs if x not in SKIP_DIRS]
        rel = d.replace(os.sep, "/")
        if re.search(r"/(Templates?|RTOS/Template|portable/(?!GCC|MemMang)[^/]+|portable/GCC/(?!ARM_C%s)[^/]+)(/|$)" % {"cortex-m0": "M0", "cortex-m0plus": "M0", "cortex-m3": "M3", "cortex-m4": "M4F", "cortex-m7": "M7"}[cpu], rel): dirs[:] = []; continue
        for f in files:
            if f.endswith(HDR_EXT): incs.add(d)
            if f.endswith((".c",) + CPP_EXT) and not f.endswith("_template.c") and (not re.search(r"FatFs/src/option(/|$)", rel) or _fatfs_option_used(pj["proj"], f)): srcs.append(os.path.join(d, f))
    spec = source_list(pj["proj"], keil=False)
    if spec and any(in_source_list(spec, s) for s in srcs): srcs = [s for s in srcs if in_source_list(spec, s)]
    srcs = _one_heap(srcs)
    fpu = ["-mfpu=" + ST_FPU[pj["family"]], "-mfloat-abi=hard"] if pj["family"] in ST_FPU else []
    elf = os.path.join(bd, "st.elf")
    cxx = os.path.join(os.path.dirname(gcc), "arm-none-eabi-g++")
    has_cpp = any(s.endswith(CPP_EXT) for s in srcs)
    if has_cpp and not os.path.exists(cxx): return {"note": "arm-none-eabi-g++ not installed: no ST build to compare with"}
    cmd = [cxx if has_cpp else gcc, "-mcpu=" + cpu, "-mthumb", *fpu, opt, "-ffunction-sections", "-fdata-sections", "-w", "-Wno-error=implicit-function-declaration", *(pj.get("cxxflags", []) if has_cpp else []), *["-D" + d for d in pj["defs"]], *["-I" + i for i in sorted(incs)],
           *([x for s in srcs for x in ("-x", "c++" if s.endswith(CPP_EXT) else "c", s)] + ["-x", "none"] if has_cpp else srcs), pj["startup"], "-T" + ld, "-Wl,--gc-sections", "--specs=nano.specs", "--specs=nosys.specs", "-lc", "-lm", "-o", elf]
    r = subprocess.run(cmd, capture_output=True, text=True, cwd=bd)
    open(os.path.join(bd, "build.log"), "w").write(r.stderr)
    if r.returncode: return {"note": "the ST build with arm-none-eabi-gcc failed (st-build/build.log): " + next((l for l in r.stderr.splitlines() if "error" in l), "see log")[:200]}
    s = size_of(os.path.join(os.path.dirname(gcc), "arm-none-eabi-size"), elf)
    if not s: return {"note": "arm-none-eabi-size printed nothing for the ST image"}
    s["how"] = f"arm-none-eabi-gcc {opt}, the project's HAL and linker script, newlib-nano"
    return s


# ------------------------------------------------------------------ build
def build_errors(pj, txt, alt=None):
    """The `error:` lines of the build's compiler output as the check's records (file, line, msg, abs), each once. The tail of the log is warnings; these are what stopped it.
    alt: a second folder whose files are named relative to it too (the patched copies, which sit in the same layout as the project)."""
    out, seen = [], set()
    for line in txt.splitlines():
        m = ERR.match(line)
        if not m: continue
        a = m.group("file")
        k = (a, int(m.group("line")), m.group("msg"))
        if k in seen: continue
        seen.add(k)
        out.append({"file": os.path.relpath(a, pj["proj"]) if a.startswith(pj["proj"]) else os.path.relpath(a, alt) if alt and a.startswith(alt) else a, "line": int(m.group("line")), "msg": m.group("msg"), "abs": a, "step": "build"})
    return out


def feature_flags(names):
    """The -D flags build.sh adds when a program's objects call a feature the layer builds only on request, read from the call names instead of the objects:
    -DFR_WANT_ENC=1 for HAL_TIM_Encoder_* and __HAL_TIM_IS_TIM_COUNTING_DOWN (build.sh scans for fr_tim_counting_down, which that macro expands to), -DFR_WANT_INJ=1 -DFR_WANT_ADC_IRQ=1 for
    HAL_ADCEx_Injected*, -DFR_WANT_ADC_TRIG=1 for HAL_TIMEx_MasterConfigSynchronization (build.sh sets it on the small boards only; elsewhere the code it guards is always built, so the flag changes nothing there)."""
    names = set(names)
    f = []
    if any(n.startswith("HAL_TIM_Encoder_") or n == "__HAL_TIM_IS_TIM_COUNTING_DOWN" for n in names): f.append("-DFR_WANT_ENC=1")
    if any(n.startswith("HAL_ADCEx_Injected") for n in names): f += ["-DFR_WANT_INJ=1", "-DFR_WANT_ADC_IRQ=1"]
    if "HAL_TIMEx_MasterConfigSynchronization" in names: f.append("-DFR_WANT_ADC_TRIG=1")
    if any(re.fullmatch(r"HAL_SYSCFG_(Enable|Disable)VREFBUF|HAL_SYSCFG_VREFBUF_\w+", n) for n in names): f.append("-DFR_WANT_VREFBUF=1")
    if names & {"HAL_TIMEx_ConfigBreakDeadTime", "HAL_TIMEx_PWMN_Start", "HAL_TIMEx_OCN_Start", "__HAL_TIM_MOE_ENABLE"}: f.append("-DFR_WANT_BRK=1")
    return f


def layer_alone(board, syscfg, out, pinmap_dir, flags=()):
    """The layer's objects for this board and pin map, built with an empty main: what the call table is read from when the project itself does not compile. [] when that build fails.
    flags: the feature flags build.sh would have added for the program's calls (feature_flags), so a call the layer builds only on request is found and classed as carried.
    On the small boards the layer drops what the program does not call, so a call can read as missing there that a real build would carry."""
    d = os.path.join(out, "layer-alone"); os.makedirs(d, exist_ok=True)
    stub = os.path.join(d, "stub.c"); open(stub, "w").write("int main(void) { for (;;) { } }\n")
    subprocess.run(["bash", os.path.join(LAYER, "build.sh"), "layer", syscfg, stub, "-DUSE_HAL_DRIVER", "-I" + pinmap_dir, "-DFR_ST_PINMAP", "-DFR_ST_PINMAP_LABELS", *flags],
                   capture_output=True, text=True, env=dict(os.environ, BOARD=board, OUT=d), stdin=subprocess.DEVNULL)
    objd = os.path.join(d, "layer", "obj")
    return sorted(os.path.join(objd, f) for f in (os.listdir(objd) if os.path.isdir(objd) else []) if re.fullmatch(r"o\d+\.o", f) and f != "o1.o")


def build(pj, board, syscfg, out, pinmap_dir, subst=None, name="build"):
    """Builds the image with build.sh (build_rtos.sh for a CMSIS-RTOS project). subst: {original file: patched copy} (--try-suggested): the originals are compiled through a
    virtual file system overlay (write_overlay) that shows the copies at their paths, as the check pass does, and the project folder is never touched. name: the folder under <out> the build goes to."""
    srcs, incs = pj["srcs"], list(pj["incs"])
    trydir = os.path.join(out, "try")
    env = dict(os.environ, BOARD=board, OUT=os.path.join(out, name))
    if pj.get("cxxflags"): env["FR_CXXFLAGS"] = " ".join(pj["cxxflags"])      # build.sh gives these to the C++ sources only
    args = ["port", syscfg, *srcs, *["-I" + i for i in incs], "-I" + pinmap_dir, *["-D" + d for d in pj["defs"]], "-DFR_ST_PINMAP", "-DFR_ST_PINMAP_LABELS",
            "-Wno-error=implicit-function-declaration",      # as the project's GCC: the check pass already stopped on any ST name that has no declaration
            *(["-ivfsoverlay" + write_overlay(out, subst)] if subst else []),      # the same overlay the check pass used: the originals are compiled, and every file they include, quoted or not, comes from the copies
            "-fmacro-prefix-map=" + pj["proj"].rstrip("/") + "/="]   # __FILE__ as the project's own build has it (Core/Src/main.c): a logger that prints it into a fixed buffer overflows on a full path
    if pj["rtos_wrap"]:
        if board not in RTOS_BOARDS: raise Stop("build", f"the project uses FreeRTOS; the RTOS build exists for {' and '.join(RTOS_BOARDS)} only, not {board}")
        fr = pj["freertos_dir"]
        mw = os.path.join(out, "mw" if name == "build" else "mw-" + name); os.makedirs(os.path.join(mw, "mw"), exist_ok=True)
        link = os.path.join(mw, "mw", "PROJECT-FreeRTOS")
        if os.path.islink(link): os.unlink(link)
        os.symlink(fr, link)                       # the project's own CMSIS-RTOS wrapper, where build_rtos.sh looks for one
        env.update(MW=mw, WRAP=pj["rtos_wrap"], CUBE="PROJECT")
        script = os.path.join(LAYER, "..", "st_middleware", "freertos", "build_rtos.sh")
    else: script = os.path.join(LAYER, "build.sh")
    r = subprocess.run(["bash", script, *args], capture_output=True, text=True, env=env, stdin=subprocess.DEVNULL)
    img = os.path.join(out, name, "port", "port.out")
    if r.returncode or not os.path.exists(img):
        txt = r.stdout + r.stderr
        try: txt += open(os.path.join(out, name, "port", "build.log"), errors="replace").read()
        except OSError: pass
        und = sorted(set(re.findall(r"undefined symbol: (\S+)", txt)))
        if und:
            s = Stop("build", f"every file compiled, but the link needs {len(und)} functions that nothing defines: " + ", ".join(und[:30])
                     + ("\n" + "\n".join(l for l in txt.splitlines() if "undefined symbol" in l or "referenced by" in l)[:3000]))
            s.undefined = und
            raise s
        errs = build_errors(pj, txt, trydir if subst else None)
        if errs:
            lines = {(e["abs"], e["line"]) for e in errs}
            raise Stop("build", f"the check passed, then the build stopped on {len(errs)} errors on {len(lines)} lines in {len({e['abs'] for e in errs})} files; the first is {errs[0]['file']}:{errs[0]['line']}: {errs[0]['msg'][:120]}\n"
                       + "\n".join(f"{e['file']}:{e['line']}: {e['msg'][:160]}" for e in errs[:30]) + (f"\n... {len(errs) - 30} more in port-report.json" if len(errs) > 30 else ""), errs)
        raise Stop("build", "every file compiled alone but the build failed:\n" + "\n".join(txt.strip().splitlines()[-12:]))
    return img


# ------------------------------------------------------------------ fit, register touches, verdict inputs
def project_files(pj):
    """The project's own .c files (the check pass's list) and the .h files beside its include folders: where a register touch is looked for."""
    hs = []
    for d in pj.get("incs", []):
        try: hs += [os.path.join(d, f) for f in sorted(os.listdir(d)) if f.endswith(HDR_EXT)]
        except OSError: pass
    return list(pj.get("srcs", [])) + hs


def touch_scan(pj, chk):
    """regscan over the project's own files, with the check pass's errors as the 'does not compile' evidence. None when there is nothing to scan."""
    if not pj.get("srcs"): return None
    import regscan
    errs = None
    if chk is not None:
        errs = {}
        for c in chk:
            for e in c["errors"]: errs.setdefault((e["abs"], e["line"]), e["msg"])
    return regscan.scan(project_files(pj), pj["proj"], errs, header_kind, LAYER)


def chip_of(board):
    try:
        import fit
        return {k: v for k, v in fit.chip_csv().get(board, {}).items() if k in ("flash_kb", "ram_kb", "clock_mhz")}
    except Exception: return {}


def fit_for(pj, board_ids=None):
    """cubemx/fit.py over the project's .ioc, with the console UART read from the program and the RAM and flash of its linker script."""
    import fit
    ld = next((l for l in pj.get("lds", []) if "FLASH" in os.path.basename(l).upper()), (pj.get("lds") or [None])[0])
    return fit.fit_ioc(pj["ioc"], ld, console_uart(pj), board_ids)


def choose_board(pj):
    """--to auto: the best-ranked board that this tool can build for (the RTOS build only has two), and one sentence on why."""
    import fit
    allowed = [b for b in (RTOS_BOARDS if pj.get("rtos_wrap") else tuple(BOARDS)) if b in fit.board_ids()]
    f = fit_for(pj)
    best, why = fit.best_of(f, allowed)
    return best["id"], why, f


# ------------------------------------------------------------------ report
def scrub(t, pj, out):
    """No path of this machine in what is kept: compiler messages carry the project's and the output folder's full paths."""
    for a, b in ((pj["proj"] + os.sep, ""), (pj["root"] + os.sep, ""), (os.path.abspath(out) + os.sep, "<out>/"), (LAYER + os.sep, "<layer>/"), (os.path.expanduser("~") + os.sep, "~/")): t = t.replace(a, b)
    return t


def error_row(e):
    src = ""
    try: src = open(e["abs"], errors="replace").read().split("\n")[e["line"] - 1].strip()[:110] if e["line"] else ""
    except (OSError, IndexError): pass
    return f"| `{e['file']}:{e['line']}`" + (f"<br>`{src.replace('|', chr(92) + '|').replace('`', chr(39))}`" if src else "") + f" | {e['msg'][:160].replace('|', '/')} | {hint(e['msg'])} |"


def error_rows(pj, chk, held, own=False):
    """Table rows of the check's errors, 40 per file at most; the held ones (middleware not in the repository) only when held is True, the project's own bugs only when own is True."""
    L = []
    for c in chk:
        es = [e for e in c["errors"] if bool(e.get("held")) == held and bool(e.get("own_bug")) == own]
        L += [error_row(e) for e in es[:40]]
        if len(es) > 40: L.append(f"| `{os.path.relpath(c['file'], pj['proj'])}` | {len(es) - 40} more errors in this file | |")
    return L


def middleware_of(pj):
    """The middleware the project carries, and the ones its CubeMX file enables."""
    return sorted(set(pj.get("middleware", [])) | set(pj.get("mw_ioc", [])))


def source_line(pj):
    how = pj.get("source_list", "folder walk")
    n, d = len(pj["srcs"]), len(pj.get("dropped", []))
    if how.startswith("folder walk"):
        return "no explicit list in the project (no Makefile C_SOURCES, no Keil project): every .c and C++ file under the project folder was compiled" + (" (" + how[len("folder walk"):].strip(" ()") + ")" if how != "folder walk" else "") + "."
    what = {"Makefile C_SOURCES": "the Makefile's C_SOURCES", "Keil project": "the Keil project's file list"}.get(how, how)
    return f"{what}: {n} files compiled" + (f", {d} files in the folder not built" if d else "") + "."


def read_first(pj):
    """Lines at the top of the report that explain a pile of 'header not found' errors before the reader meets them."""
    L = []
    sm = pj.get("empty_submodules") or []
    if sm: L += [f"**Empty submodule folders:** {', '.join('`' + x + '`' for x in sm)}. The project was cloned without its submodules, so headers that live there are reported as not found. Clone with `--recurse-submodules` and run again."]
    for m in pj.get("mw_missing", []):
        L += [f"**{MW_TITLE[m]} is enabled in the CubeMX file but its sources are not in this repository; CubeMX regenerates them.** Header errors for it are grouped under that line and are not counted as lines to change."]
    return L + [""] if L else []


def write_report(out, pj, board, pins, chk, calls, clock, sizes, stop, image, pinrep, run=None, extra=None):
    import ioc2ti
    import verdict
    extra = extra or {}
    be = extra.get("build_errors") or (stop.errors if stop is not None and getattr(stop, "errors", None) else [])
    n_err = n_errors(chk, be); n_msg = n_messages(chk, be); n_held = len(held_lines(chk)); n_own = len(own_bug_lines(chk))
    cl = lambda k: [r for r in calls if r["class"] == k]
    vd = verdict.verdict({"board": board, "chk": chk, "calls": calls, "touches": extra.get("touches"), "build_errors": be, "pins": pins, "clock": clock, "sizes": sizes, "stop": stop, "run": run, "chip": chip_of(board)})
    L = [f"# Port report: {os.path.basename(pj['root'])} to {board}", ""] + read_first(pj) + vd["lines"]
    if extra.get("choice"): L += ["## Board choice", "", f"`--to auto` chose **{board}**: {extra['choice']['why']} The ranked table of every board in the database is in `fit/FIT.md`.", ""]
    if stop: L += [f"**Stopped at step \"{stop.step}\": {str(stop).splitlines()[0]}**", ""] + (["```", *str(stop).splitlines()[1:], "```", ""] if "\n" in str(stop) else [])
    elif run: L += [f"**Built and flashed.** {run.get('summary', '')}", ""]
    else: L += ["**Built.** An image linked with no line of the project changed. Nothing here says it behaves: only a board run does.", ""]
    if pj.get("chip_headers"): L += ["- Headers answered by the layer from `pins/` (a chip header the project includes by its exact part name, CMSIS 4 core headers for ST's CMSIS-RTOS): " + ", ".join(f"`{n}`" for n in pj["chip_headers"])]
    if pj.get("own_funcs"): L += ["- Functions the project defines itself, so the layer's are switched off for this build: " + ", ".join(f"`{n}`" for n in pj["own_funcs"])]
    if pj.get("own_names"): L += ["- Names the project uses as its own (ST's instance of that name is not on its chip, so the layer's is switched off for this build): " + ", ".join(f"`{n}`" for n in pj["own_names"])]
    L += [f"- Project: {pj['mcu']} ({pj['device_define']}), {len(pj['srcs'])} source files of its own" + (f", middleware: {', '.join(middleware_of(pj))}" if middleware_of(pj) else ""),
          f"- CubeMX file: `{os.path.relpath(pj['ioc'], pj['root'])}`",
          f"- Source list: {source_line(pj)}",
          f"- Calls to ST's HAL, LL and BSP: {len(calls)} different ({len(cl('carried'))} carried, {len(cl('stand-in'))} stand-in, {len(cl('missing'))} missing"
          + (f", {len(cl('unknown'))} not classified" if cl("unknown") else "") + ")",
          *([f"- **Known not to work as written:** {'; '.join((' and '.join(s['instances']) + ' got no pins on this board') if s.get('unrouted') else (' and '.join(s['instances']) + ' share one ' + s['kind']) for s in pins['shared'] if s['kind'] != 'timer')} (see Pins)"] if pins and any(s["kind"] != "timer" for s in pins.get("shared", [])) else []),
          f"- Lines a person must change: {n_err}" + verdict.lines_note({"lines_to_change": n_err, "messages": n_msg, "held_lines": n_held, "held_by": sorted({e['held'] for c in chk for e in c['errors'] if e.get('held')})}) if chk is not None else "- Lines a person must change: not checked (stopped before the compile)"]
    if pins: L.append(f"- Pins: {len(pins['mapped'])} mapped, {len(pins['unmapped'])} not mapped, {len(pins['handled'])} need no pin")
    if image: L.append(f"- Image: `{os.path.relpath(image, out)}`")
    st_mw = [m for m in pj["middleware"] if m in ("USB_DEVICE", "USB_HOST")]
    if st_mw: L.append(f"- ST middleware in the project and not built ({', '.join(st_mw)}): ST publishes it under its SLA0044 licence, which limits use to ST devices. "
                       "Calls into it show as errors below; the replacement is a USB stack that is free to run on this chip.")
    if pj["cpp"]: L.append(f"- {len(pj['cpp'])} of the source files are C++, compiled with TI Arm Clang as `{' '.join(pj.get('cxxflags', []))}` (the project file's standard, else CubeIDE's)")
    ln = [(os.path.relpath(c["file"], pj["proj"]), c["linkage"]) for c in (chk or []) if c.get("linkage")]
    if ln: L.append("- **C++ linkage on a name that C code calls:** " + "; ".join(f"`{f}` defines " + ", ".join(f"`{n}`" for n in names) for f, names in ln) + ". "
                    "The layer and the start-up file reach these by their C names, so the weak C version stays in force and this function is never called; the fix is `extern \"C\"` on the definition.")
    if pj["dropped"]: L.append(f"- {len(pj['dropped'])} source files are in the folder but not in the project file, and were left out")
    L += ["", "## Lines to change", ""]
    if chk is None: L.append("Not checked.")
    elif not n_err and not n_held and not n_own: L.append("None: every file compiled unchanged.")
    elif not n_err: L.append("None to change for the port: every remaining error is " + " and ".join(x for x in ((f"a header held by middleware that this repository does not carry ({n_held} lines, below)" if n_held else ""), (f"the project's own bug, which the ST compiler rejects too ({n_own} lines, below)" if n_own else "")) if x) + ".")
    else:
        L += ["| File and line | Compiler says | What it means |", "|---|---|---|"]
        L += error_rows(pj, chk, False)
        if be:
            L += ["", "Found by the build step (the compiler's errors in the build log; the check did not stop on them):", "", "| File and line | Compiler says | What it means |", "|---|---|---|"]
            L += [error_row(e) for e in be[:60]]
            if len(be) > 60: L.append(f"| {len(be) - 60} more | | in port-report.json |")
    if n_held:
        mws = sorted({e["held"] for c in chk for e in c["errors"] if e.get("held")})
        L += ["", "### Held by middleware that is not in this repository", "",
              " ".join(f"{MW_TITLE[m]} is enabled in the CubeMX file but its sources are not in this repository; CubeMX regenerates them." if m in pj.get("mw_missing", []) else f"The project includes {MW_TITLE[m]} headers and its folder carries no {MW_TITLE[m]} sources." for m in mws),
              f"These {n_held} header lines are not counted as lines to change.", "", "| File and line | Compiler says |", "|---|---|"]
        L += [f"| `{e['file']}:{e['line']}` | {e['msg'][:160]} |" for c in chk for e in c["errors"] if e.get("held") and not e.get("repeat")]
    if n_own:
        L += ["", "### The project's own code does not compile on the ST side either", "",
              f"These {n_own} lines stop the ST-side compiler (arm-none-eabi-gcc {pj.get('st_gcc', '')}, the ST toolchain's) as well as the TI one: NULL, a pointer, where an integer goes. Older GCC releases accept it with a warning, which is why the project may have built for its author. "
              "They are not counted as lines to change for the port. A suggested replacement is below where one is certain.", "", "| File and line | Compiler says | ST side |", "|---|---|---|"]
        for c in chk:
            for e in c["errors"]:
                if e.get("own_bug") and not e.get("repeat"):
                    src = ""
                    try: src = open(e["abs"], errors="replace").read().split("\n")[e["line"] - 1].strip()[:110]
                    except (OSError, IndexError): pass
                    L.append(f"| `{e['file']}:{e['line']}`" + (f"<br>`{src.replace('|', chr(92) + '|').replace('`', chr(39))}`" if src else "") + f" | {e['msg'][:140].replace('|', '/')} | the project's own code does not compile on the ST side either: {e['file']}:{e['line']} |")
    unk = [e for c in (chk or []) for e in c["errors"] if e.get("st_side") == "unknown"]
    if unk: L += ["", f"The ST-side compiler could not be asked about {len({(e['abs'], e['line']) for e in unk})} more lines of the same kind (no ST compiler installed, or its compile stopped on a header the folder does not carry): they stay among the lines to change."]
    if extra.get("suggest"): L += suggest_section(extra["suggest"])
    soft = [s for c in (chk or []) for s in c.get("soft", [])]
    if soft:
        L += ["", "### Accepted as the project's own compiler does", "", f"{len(soft)} calls have no declaration in scope. The project's GCC accepts that with a warning, and so does this build; "
              "the linker still has to find the function. Not a change this port needs, but each is a bug waiting in the original.", ""]
        L += [f"- `{s['file']}:{s['line']}` calls `{s['name']}`" for s in soft[:30]]
    L += ["", "## Calls", "", "Carried: the layer has a body that does the work on this chip. Stand-in: the name compiles and the call does nothing or returns an error. "
          "Missing: the layer has no such name. \"Ran\" marks a call that a passing board test of the layer makes (the call table, and the self-test, busy-system and robustness images of kick.sh, counting only calls outside their build-option blocks). It says the call was made on some board in a test that passed, not that a check looked at this call or that it ran on this board; the others build only.", ""]
    for k, title in (("missing", "Missing"), ("stand-in", "Stand-in"), ("unknown", "Not classified"), ("carried", "Carried")):
        rs = cl(k)
        if not rs: continue
        L += [f"### {title} ({len(rs)})", "", "| Call | Uses | First use | Note | Ran |", "|---|---|---|---|---|"]
        L += [f"| `{r['call']}` | {r['uses']} | `{r['first']}` | {r['why']} | {'yes' if r['ran_on_a_board'] else ''} |" for r in rs] + [""]
    L += verdict.touch_section(extra.get("touches"))
    L += ["## Pins", ""]
    if pinrep:
        L += [re.sub(r"\n## Clock tree\n.*", "", re.sub(r"^# .*\n", "", pinrep, count=1), flags=re.S).replace("\n## ", "\n### ").strip(), "",
                     "### Where the peripherals really are", ""]
        if pins.get("routed"):
            if board in ioc2ti.TIM_ADC_ROUTED:
                L += ["GPIO pins move through the table above (`st_pinmap.h`), and so does each UART, I2C and SPI, and each timer and ADC channel the CubeMX file lists: every ST instance in the table runs on its own chip block and the pins shown. "
                      "A timer or ADC channel the file has no pin for runs on the layer's own (`PERIPHERALS-" + board + ".md`).", ""]
            else:
                L += ["GPIO pins move through the table above (`st_pinmap.h`), and so does each UART, I2C and SPI the CubeMX file lists: every ST instance in the table has a UNICOMM block of its own, in the mode it needs, and the pins shown. "
                      "A timer or ADC channel does not move: it runs on the pins the layer wires for this board (`PERIPHERALS-" + board + ".md`).", ""]
            if pins.get("console"): L += [f"{pins['console']} is on the probe's serial pins: the program's own code transmits on it.", ""]
        else:
            L += ["GPIO pins move through the table above (`st_pinmap.h`). A UART, I2C, SPI, ADC or timer does not: it runs on the pins the layer wires for this board, "
                  "whatever the table says, and every ST instance of one kind shares them (`PERIPHERALS-" + board + ".md`).", ""]
        if pins.get("sysconfig") == "accepted":
            L += ["TI's SysConfig accepts the pin choice (`pins/port.syscfg`): no pin is used twice and every pin has the function it was given. The image is not built from that file: "
                  "an ST program never calls SysConfig's set-up code, so the layer sets up each peripheral itself.", ""]
        elif pins.get("sysconfig"): L += [f"**Check the pins:** {pins['sysconfig']}. The image was built all the same; the layer sets up each peripheral itself.", ""]
        if pins.get("layer_claims"): L += ["| Layer feature | Pins on this board |", "|---|---|", *[f"| {f} | {' '.join(p)} |" for f, p in pins["layer_claims"].items() if p], ""]
        else: L += ["This board has no machine-read list of those pins yet, so a clash between a moved GPIO and a layer pin was not checked.", ""]
        for s in pins.get("shared", []):
            if s["kind"] == "timer" and not s.get("unrouted"): L += [f"**Timers:** the project uses {', '.join(s['instances'])}. ST's timer names share this chip's few timers (the table in the layer's README): two ST timers that land on one chip timer cannot both run.", ""]
            elif s.get("unrouted"):
                why = [pins.get("not_placed_why", {}).get(i) or f"{i} has no pin in the CubeMX file that the pin step can map" for i in s["instances"]] if board in ioc2ti.UNICOMM_ROUTED else []   # the reasons are written for the UNICOMM chip
                L += [f"**Will not work as written:** {' and '.join(s['instances'])} got no pins on this board (see Not mapped), so its Init call returns an error." + ("".join(f" {w}." for w in dict.fromkeys(w for w in why if w))), ""]
            else: L += [f"**Will not work as written:** the project opens {' and '.join(s['instances'])}, and the layer has one {s['kind']} for all of them on this board. "
                        "The last one initialised owns it; an interrupt or DMA transfer on the other never completes.", ""]
        if pins.get("clashes"): L += ["**Clash:** " + "; ".join(f"ST {c['st_pin']} was moved to {c['ti_pin']}, which the layer uses for {c['feature']}" for c in pins["clashes"]) + ". Both work only if the program does not use that feature.", ""]
    else: L += ["Not mapped (stopped before the pin step).", ""]
    L += ["## Clock", ""]
    if clock.get("cpu_hz"):
        same = clock["cpu_hz"] == clock["requested_hz"]
        L += [f"The project asks for {clock['requested_hz'] / 1e6:g} MHz. The chip runs {clock['cpu_hz'] / 1e6:g} MHz from {clock['source']} (bus clock {clock['bus_hz'] / 1e6:g} MHz; chip limit {clock['chip_max_hz'] / 1e6:g} MHz)."
              + ("" if same else " The program is still told its own number, and delays, baud rates and timer periods are converted to keep real time; code that counts CPU cycles runs slower by that ratio."), ""]
    else: L += [clock.get("note", "Not planned."), ""]
    L += ["## Size", ""]
    ti, st = sizes.get("ti"), sizes.get("st", {})
    if ti:
        L += ["| Build | Flash (text + data) | RAM (data + bss) | How |", "|---|---|---|---|", f"| TI, {board} | {ti['flash']:,} bytes | {ti['ram']:,} bytes | TI Arm Clang, the layer, DriverLib |"]
        L += [f"| ST, {pj['mcu']} | {st['flash']:,} bytes | {st['ram']:,} bytes | {st['how']} |"] if st.get("flash") else [f"| ST | not built | | {st.get('note', '')} |"]
        L.append("")
    else: L += ["No image, so no size." + (f" ST build: {st['flash']:,} bytes of flash, {st['ram']:,} bytes of RAM ({st['how']})." if st.get("flash") else ""), ""]
    if run: L += ["## Board run", "", run.get("detail", ""), ""]
    local = lambda t: scrub(t, pj, out)
    open(os.path.join(out, "PORT-REPORT.md"), "w").write(local("\n".join(L)))
    open(os.path.join(out, "port-report.json"), "w").write(local(json.dumps({"project": os.path.basename(pj["root"]), "board": board, "stopped": {"step": stop.step, "message": str(stop)} if stop else None, "mcu": pj["mcu"],
               "sources": [os.path.relpath(s, pj["proj"]) for s in pj["srcs"]], "cxx_sources": [os.path.relpath(s, pj["proj"]) for s in pj["cpp"]], "cxxflags": pj.get("cxxflags", []),
               "source_list": pj.get("source_list", "folder walk"), "empty_submodules": pj.get("empty_submodules", []),
               "cxx_linkage": {os.path.relpath(c["file"], pj["proj"]): c["linkage"] for c in (chk or []) if c.get("linkage")}, "middleware": middleware_of(pj), "middleware_not_in_repository": pj.get("mw_missing", []), "middleware_held_by_include": pj.get("mw_inferred", []), "calls": calls,
               "lines_to_change": n_err, "messages": n_msg,
               "stage_reached": {"as_fetched": stage_of(stop), "patched": ((extra.get("suggest") or {}).get("patched") or {}).get("stage")},
               "errors": [{k: e[k] for k in ("file", "line", "msg") + (("held",) if e.get("held") else ()) + (("own_bug",) if e.get("own_bug") else ()) + (("st_side",) if e.get("st_side") else ())} for c in (chk or []) for e in c["errors"]] + [{k: e[k] for k in ("file", "line", "msg", "step")} for e in be], "pins": pins, "clock": clock, "sizes": sizes,
               "image": os.path.relpath(image, out) if image else None, "run": run, "verdict": vd["json"], "register_touches": extra.get("touches"),
               "suggested": ({"replacements": [{k: p[k] for k in ("file", "line", "old", "new", "kind") + tuple(x for x in ("uses", "covers", "names") if x in p)} for p in extra["suggest"]["patches"]], "needs_a_person": [{k: p[k] for k in ("file", "line", "group", "detail")} for p in extra["suggest"]["person"]],
                              "patch_written": extra["suggest"].get("patch_written", True), "patched": extra["suggest"].get("patched"), "before": extra["suggest"]["before"], "after": extra["suggest"]["after"], "unresolved": extra["suggest"]["unresolved"]} if extra.get("suggest") else None),
               "board_choice": ({"board": board, "why": extra["choice"]["why"]} if extra.get("choice") else None)}, indent=1)))


# ------------------------------------------------------------------ suggested changes
def _tally(chk):
    return {"files": len(chk), "files_ok": sum(1 for c in chk if not c["errors"]), "lines": n_errors(chk)}


STAGES = ("intake", "pins", "check", "build", "image")      # how far a run gets: the stage where it ended (image: it linked)


def stage_of(stop):
    """The rung of STAGES a run ended on: its stop step, or image when nothing stopped it."""
    if stop is None or stop.step in ("flash", "run"): return "image"
    return stop.step if stop.step in STAGES else "intake"


def patched_result(res, pj, board, syscfg, out, pinout, cc):
    """What the project reaches with the suggested patch applied to copies: check (files still fail), build (every file compiles, the build or link stops), image (linked).
    Only when every file compiles is the build tried, from the copies, the same way build() builds an unpatched project."""
    aft = res["after"]
    d = {"stage": "check", "files": aft["files"], "files_ok": aft["files_ok"], "lines": aft["lines"], "build_tried": False, "errors": [], "undefined": [], "message": None, "image": None, "flash": None, "ram": None}
    if aft["files_ok"] != aft["files"] or syscfg is None: return d
    d["stage"], d["build_tried"] = "build", True
    try: img = build(pj, board, syscfg, out, pinout, subst=res["mapping"], name="build-patched")
    except Stop as s:
        d["message"] = str(s)
        d["errors"] = [{k: e[k] for k in ("file", "line", "msg")} for e in (s.errors or [])]
        d["undefined"] = list(getattr(s, "undefined", []))
        return d
    sz = size_of(cc + "/bin/tiarmsize", img)
    d.update(stage="image", image=os.path.relpath(img, out), flash=sz["flash"], ram=sz["ram"])
    return d


def suggest_step(a, pj, chk, out, sdk, cc, board, pinout, syscfg=None):
    """Suggested changes for the error lines that are a mechanical register access (port/suggest.py), written to <out>/suggested.patch. The project is never edited.
    With --try-suggested the patch is applied to COPIES under <out>/try and the check is run again."""
    import suggest
    errs = [e for c in chk for e in c["errors"] if not e.get("repeat") and not e.get("held") and e["abs"].startswith(pj["proj"] + os.sep)]
    res = suggest.suggest(errs, project_files(pj), pj["proj"])
    res["before"] = _tally(chk); res["after"] = None; res["unresolved"] = []; res["patched"] = None; res["mapping"] = {}
    patch = suggest.unified_diff(res["patches"], pj["proj"], a.patch_context)
    res["patch_written"] = bool(patch.strip())
    pf = os.path.join(out, "suggested.patch")
    if res["patch_written"]: open(pf, "wb").write(scrub(patch, pj, out).encode("latin-1", "replace"))
    elif os.path.exists(pf): os.unlink(pf)                      # an empty file says nothing: no suggestion means no file
    if getattr(a, "try_suggested", False):
        if res["patches"]:
            res["mapping"] = suggest.apply_copies(res["patches"], pj["proj"], os.path.join(out, "try"))
            own = {(e["abs"], e["line"]) for c in chk for e in c["errors"] if e.get("own_bug")}
            chk2 = check(pj, sdk, cc, board, out, [pinout], subst=res["mapping"], tag="2", **({"own": own} if own else {}))
            res["after"] = _tally(chk2)
            still = {(e["abs"], e["line"]) for c in chk2 for e in c["errors"]}
            res["unresolved"] = [{"file": p["file"], "line": p["line"]} for p in res["patches"] if (p["abs"], p["line"]) in still]
            res["patched"] = patched_result(res, pj, board, syscfg, out, pinout, cc)
        else: res["after"] = dict(res["before"])
    say("suggest", f"{len(res['patches'])} lines with a suggestion, {len({(p['file'], p['line']) for p in res['person']})} lines for a person" + ("" if res["patch_written"] else "; no suggestion, no suggested.patch written") + (f"; with the patch applied to copies: {res['after']['lines']} lines to change (was {res['before']['lines']}), {res['after']['files_ok']} of {res['after']['files']} files compile" if res["after"] else "")
        + (f"; patched copies reach {res['patched']['stage']}" + (f": {res['patched']['flash']:,} bytes flash, {res['patched']['ram']:,} bytes RAM" if res["patched"]["stage"] == "image" else "") if res.get("patched") else ""))
    return res


def suggest_section(sg):
    """The report's 'Suggested changes' section."""
    import suggest
    L = ["", "## Suggested changes", "",
         "For each line above that is a direct register access with one certain HAL call, the replacement is shown here and written to `suggested.patch` (paths relative to the project folder, `patch -p1`). "
         "The project is not edited. A replacement here is a build suggestion: it compiles against the layer, it has not run on a board. Where no replacement is certain, the line is listed as needing a person, with the reason.", ""]
    pt = sg["patches"]
    if pt:
        L += [f"### Replacements ({len(pt)} lines)", "", "| File and line | Now | Suggested |", "|---|---|---|"]
        esc = lambda t: t.strip().replace("|", "\\|").replace("`", "'").replace("\r", "").replace("\n", " then ")[:150]
        for p in pt[:60]: L.append(f"| `{p['file']}:{p['line']}` ({p['kind']}" + (f"; the compiler stops at {len(p['covers'])} {'line' if len(p['covers']) == 1 else 'lines'} that use " + ", ".join(f"`{n}`" for n in p["names"]) if p.get("covers") else f"; {p['uses']} {'use' if p['uses'] == 1 else 'uses'}" if p.get("uses") else "") + f") | `{esc(p['old'])}` | `{esc(p['new'])}` |")
        if len(pt) > 60: L.append(f"| {len(pt) - 60} more | | in `suggested.patch` |")
        L.append("")
    else: L += ["No suggestion: no line has a certain replacement, so no `suggested.patch` was written.", ""]
    if sg.get("after") and pt:
        b, a_ = sg["before"], sg["after"]
        L += ["### With the suggested patch applied to a copy", "",
              f"Lines to change {b['lines']} before, {a_['lines']} after. Files that compile {b['files_ok']} of {b['files']} before, {a_['files_ok']} of {b['files']} after. "
              "The patch was applied to copies under `<out>/try`; the project folder is not touched. The result above this block is the project as fetched and is unchanged."]
        if sg["unresolved"]: L += ["", "Replaced lines the compiler still rejects: " + ", ".join(f"`{u['file']}:{u['line']}`" for u in sg["unresolved"][:20]) + "."]
        pr = sg.get("patched")
        if pr:
            L += ["", f"**Stage reached with the patch: {pr['stage']}.**", ""]
            if pr["stage"] == "check": L.append(f"{b['files'] - a_['files_ok']} files still do not compile, so no build was tried.")
            elif pr["stage"] == "build":
                L.append("Every file compiles. The build did not link an image.")
                if pr["undefined"]: L += ["", f"The link needs {len(pr['undefined'])} names that nothing defines: " + ", ".join(f"`{n}`" for n in pr["undefined"][:30]) + "."]
                elif pr["errors"]:
                    L += ["", "The compiler's errors:", "", "| File and line | Compiler says |", "|---|---|"]
                    L += [f"| `{e['file']}:{e['line']}` | {e['msg'][:160].replace('|', chr(92) + '|')} |" for e in pr["errors"][:30]]
                    if len(pr["errors"]) > 30: L.append(f"| {len(pr['errors']) - 30} more | in port-report.json |")
                elif pr["message"]: L += ["", "```", *pr["message"].splitlines()[:14], "```"]
            else: L.append(f"Every file compiles and the image links: {pr['flash']:,} bytes of flash, {pr['ram']:,} bytes of RAM (`{pr['image']}`).")
            L += ["", "Compiles and links against the layer: nothing ran on a board, so this says nothing about behaviour."]
        else: L += ["", "Compiled only: nothing was linked or run."]
        L.append("")
    if sg["person"]:
        L += [f"### Needs a person ({len({(p['file'], p['line']) for p in sg['person']})} lines)", ""]
        for g, why, detail, files in suggest.person_groups(sg["person"]):
            L += [f"- **{g}.** {why}." + (f" Here: {detail}." if detail else "")]
            L += [f"  - `{f}`: line{'s' if len(ls) > 1 else ''} {suggest.line_ranges(ls)}" for f, ls in files]
        L.append("")
    return L


# ------------------------------------------------------------------ driver
def fit_only(a):
    """frl port <folder> --fit: the ranked table of every board in the database, no build."""
    out = os.path.abspath(a.out or os.path.join(os.getcwd(), "frl-fit-" + os.path.basename(os.path.abspath(a.project))))
    try: pj = intake(a.project, a.ioc)
    except Stop as s:
        print(f"STOPPED at {s.step}: {s}", file=sys.stderr); return 2
    import fit
    f = fit_for(pj)
    os.makedirs(out, exist_ok=True)
    open(os.path.join(out, "FIT.md"), "w").write(fit.to_markdown(f)); json.dump(f, open(os.path.join(out, "fit.json"), "w"), indent=1)
    for r in f["boards"]: say("fit", f"{r['rank']}. {r['name']}: {r['verdict']}" + (f" ({fit.reason_of(r)[:120]})" if r["misses"] or r["unplaced"] else ""))
    say("fit", f.get("coverage", "") + " " + os.path.join(out, "FIT.md"))
    return 0


def port(a):
    if getattr(a, "fit", False): return fit_only(a)
    if not a.to: print("frl port: --to <board> or --to auto or --fit", file=sys.stderr); return 2
    board = a.to
    out = os.path.abspath(a.out or os.path.join(os.getcwd(), "frl-port-" + os.path.basename(os.path.abspath(a.project))))
    os.makedirs(out, exist_ok=True)
    pj = {"root": os.path.abspath(a.project), "proj": a.project, "mcu": "?", "device_define": "?", "srcs": [], "cpp": [], "dropped": [], "middleware": [], "ioc": a.project}
    pins = chk = image = pinrep = None; calls, clock, sizes, stop = [], {}, {}, None
    extra = {}
    try:
        if board not in BOARDS and board != "auto": raise Stop("intake", f"unknown board {board}: auto or one of {', '.join(BOARDS)}")
        sdk, cc = tools()
        pj = intake(a.project, a.ioc)
        if board == "auto":                             # the fit table decides: best-ranked board this tool can build for
            board, why, f = choose_board(pj)
            import fit
            os.makedirs(os.path.join(out, "fit"), exist_ok=True)
            open(os.path.join(out, "fit", "FIT.md"), "w").write(fit.to_markdown(f)); json.dump(f, open(os.path.join(out, "fit", "fit.json"), "w"), indent=1)
            extra["choice"] = {"why": why}
            say("fit", f"--to auto: {board}. {why}")
        say("intake", f"{pj['mcu']}, {len(pj['srcs'])} source files" + (f" ({len(pj['cpp'])} C++)" if pj["cpp"] else "") + f", {len(pj['incs'])} include folders, defines {' '.join(pj['defs'])}" + (f", middleware {' '.join(middleware_of(pj))}" if middleware_of(pj) else ""))
        say("intake", "source list: " + source_line(pj))
        if pj.get("empty_submodules"): say("intake", "empty submodule folders: " + ", ".join(pj["empty_submodules"]) + " (headers there will be reported as not found)")
        for m in pj.get("mw_missing", []): say("intake", f"{MW_TITLE[m]} is enabled in the CubeMX file but its sources are not in this repository; CubeMX regenerates them")
        if not pj["srcs"]: raise Stop("intake", "no C or C++ source files of the project's own were found beside the .ioc")
        import ioc2ti
        pinout = os.path.join(out, "pins")
        console = console_uart(pj)
        force = dict(x.upper().split("=", 1) for x in (a.pin or []))
        pins, _, _, pinrep = ioc2ti.convert(pj["ioc"], board, pinout, "port", vcp=console, force=force)
        pj["own_names"] = own_names(pj, pinout)
        pj["chip_headers"] = chip_headers(pj, pinout)
        if pj["chip_headers"]: say("intake", "headers answered by the layer: " + ", ".join(pj["chip_headers"]))
        if pj["own_names"]: say("intake", "names the project uses as its own, not as ST's instance: " + ", ".join(pj["own_names"]))
        if pj.get("own_funcs"): say("intake", "functions the project defines itself, so the layer's are left out: " + ", ".join(pj["own_funcs"]))
        lost = [f"{s}={t}" for s, t in force.items() if not any(m["st_pin"] == s and m["ti_pin"] == t for m in pins["mapped"])]
        if lost: raise Stop("pins", "--pin could not be honoured (the ST pin must be a GPIO in the CubeMX file and the TI pin a free pin on port A or B, or C on the LP-MSPM0G3519): " + ", ".join(lost))
        pins["console"], pins["routed"] = console, board in ioc2ti.ROUTED_BOARDS
        say("pins", f"{pins['status']}: {len(pins['mapped'])} mapped, {len(pins['unmapped'])} not mapped" + (f"; console {console}" if console else ""))
        # The image is built with the board's own minimal SysConfig file (the one every board run of the layer used). The file ioc2ti wrote stays in
        # pins/ as the record of the pin choice: an ST program never calls SYSCFG_DL_init, the layer sets up each peripheral itself, and TI's
        # generated code names instances (I2C1, SPI0) that ST's names shadow once the layer header is in force.
        syscfg = os.path.join(LAYER, "test", "selftest.syscfg") if board == "mspm0g3507" else os.path.join(LAYER, "boards", board, "selftest.syscfg")
        try:                                            # TI's own tool checks the pin choice (a clash, a function the pin lacks); its output is not built
            sysconfig(sdk, os.path.join(pinout, "port.syscfg"), os.path.join(pinout, "gen")); pins["sysconfig"] = "accepted"
        except Stop as s: pins["sysconfig"] = str(s)
        say("pins", "SysConfig accepts the pin choice" if pins["sysconfig"] == "accepted" else pins["sysconfig"])
        pins["layer_claims"], pins["clashes"] = layer_claims(board, pins)
        if pins["routed"]:                              # the layer's own UART, I2C and SPI pins are not used: the routes are (so are its PWM and ADC pins when the pin step routed a timer or an ADC channel)
            gone = r"(uart|i2c|spi" + ("|pwm" if pins["tim_routes"] else "") + ("|adc" if pins["adc_routes"] else "") + ")"
            pins["layer_claims"] = {f: p for f, p in pins["layer_claims"].items() if not re.match(gone, f)}
            pins["clashes"] = [c for c in pins["clashes"] if not re.match(gone, c["feature"])]
        pins["shared"] = shared_instances(pj, pins["routes"] if pins["routed"] else None, pins["tim_routes"] if board in ioc2ti.TIM_ADC_ROUTED else None)   # the LP-MSPM0G5187 routes UART, I2C and SPI only
        pins["not_placed_why"] = {}
        for u in pins["unmapped"]:                       # an instance that got no block: the pin step's reason, once per instance
            m = re.match(r"(LPUART|USART|UART|I2C|SPI)(\d+)_", u["st_signal"])
            if m and u["code"] == "no-fit": pins["not_placed_why"].setdefault(m.group(1) + m.group(2), u["reason"])
        sysconfig(sdk, syscfg, os.path.join(out, "check", "gen"))
        clock = clock_plan(pj, sdk, board, out)
        if not a.no_st_build:
            sizes["st"] = st_build(pj, out, a.opt)
            say("st-build", f"{sizes['st']['flash']:,} bytes flash, {sizes['st']['ram']:,} bytes RAM" if sizes["st"].get("flash") else sizes["st"]["note"])
        chk = check(pj, sdk, cc, board, out, [pinout])
        n_err = n_errors(chk); bad = [c for c in chk if c["errors"]]
        n_held = len(held_lines(chk)); n_msg = n_messages(chk)
        say("check", f"{len(chk) - len(bad)} of {len(chk)} files compile unchanged" + (f"; {n_err} lines to change ({n_msg} compiler messages) in {len(bad)} files" if bad else "") + (f"; {n_held} more header lines held by {' and '.join(MW_TITLE[m] for m in sorted({e['held'] for c in chk for e in c['errors'] if e.get('held')}))}, not in this repository" if n_held else "") + (f"; {len(own_bug_lines(chk))} more lines are the project's own bug (its code does not compile on the ST side either)" if own_bug_lines(chk) else ""))
        used = used_calls(pj)
        if bad:
            try: extra["suggest"] = suggest_step(a, pj, chk, out, sdk, cc, board, pinout, syscfg)
            except Exception as e: say("suggest", f"suggested changes skipped, {type(e).__name__}: {e}")      # the report and its errors do not depend on them
        if bad:
            calls = classify(pj, used, chk, layer_alone(board, syscfg, out, pinout, feature_flags(used) + ["-D" + x for x in pj["defs"] if x.startswith("STM32")]), cc)   # the ST chip define too: some layer code is chosen by the source family (the VREFBUF scale table)
            e = next((x for c in bad for x in c["errors"] if not x.get("held") and not x.get("own_bug")), next((x for c in bad for x in c["errors"] if not x.get("held")), bad[0]["errors"][0]))
            n_own = len(own_bug_lines(chk))
            raise Stop("check", f"{len(bad)} of {len(chk)} files do not compile against the layer ({n_err} lines to change" + (f", {n_msg} compiler messages" if n_msg != n_err else "") + (f", and {n_own} lines of the project's own that the ST compiler rejects too" if n_own else "") + f"); the first is {e['file']}:{e['line']}: {e['msg'][:140]}. The report lists every line.")
        os.environ.setdefault("FR_OPT", a.opt)
        image = build(pj, board, syscfg, out, pinout)
        objd = os.path.join(out, "build", "port", "obj")
        layer_objs = [os.path.join(objd, f"o{k}.o") for k in range(len(pj["srcs"]) + 1, len(os.listdir(objd)) + 1) if os.path.exists(os.path.join(objd, f"o{k}.o"))]
        calls = classify(pj, used, chk, layer_objs, cc)
        sizes["ti"] = size_of(cc + "/bin/tiarmsize", image)
        say("build", f"{image}: {sizes['ti']['flash']:,} bytes flash, {sizes['ti']['ram']:,} bytes RAM")
    except Stop as s:
        stop = s
        if not calls and pj["srcs"]:
            try: calls = classify(pj, used_calls(pj), chk or [], [], tools()[1])
            except Exception: pass
    run = None
    if a.flash and not stop:
        try: run = flash_and_watch(a, board, image, out)
        except Stop as s: stop = s
    try: extra["touches"] = touch_scan(pj, chk)
    except Exception as e: extra["touches"] = None; say("scan", f"the register scan failed: {e}")
    write_report(out, pj, board, pins, chk, calls, clock, sizes, stop, image, pinrep, run, extra)
    say("report", os.path.join(out, "PORT-REPORT.md"))
    if stop:
        print(f"STOPPED at {stop.step}: {stop}", file=sys.stderr); return 2
    return 0


def flash_and_watch(a, board, image, out):
    if not a.probe or not a.console: raise Stop("flash", "--flash needs --probe <serial> (python3 tools/frl/frl.py detect) and --console <serial port>")
    frl = [sys.executable, os.path.join(REPO, "tools", "frl", "frl.py")]
    r = subprocess.run([*frl, "backup", "--board", board, "--probe", a.probe], capture_output=True, text=True)
    if r.returncode: raise Stop("flash", "the backup failed, so nothing was written to the board: " + (r.stdout + r.stderr).strip().splitlines()[-1][:200])
    env = dict(os.environ, BOARD=board, PROBE=a.probe, CONSOLE=a.console, BAUD=str(a.baud))
    if a.boot_once: env["NOVERIFY"] = "1"     # a program that prints once at boot: the read-back verify would halt it mid-line (run.sh)
    logs, shown = [], []
    for n in range(1, a.runs + 1):
        log = os.path.join(out, f"console-run{n}.log")
        r = subprocess.run([sys.executable, os.path.join(REPO, "tools", "frl", "lock.py"), "exec", "--serial", a.probe, "--", os.path.join(LAYER, "run.sh"), image, log, str(a.seconds)],
                           capture_output=True, text=True, errors="replace", env=env)      # a console can carry bytes that are not text (a bit-banged UART's first edge)
        if r.returncode: raise Stop("flash", f"run {n}: flash or console capture failed (see {log}.flash): " + ((r.stdout + r.stderr).strip().splitlines() or ["no output"])[-1][:200])
        txt = open(log, errors="replace").read() if os.path.exists(log) else ""
        lines = [l for l in txt.splitlines() if l.strip() and not l.startswith("#")]
        logs.append({"log": log, "lines": len(lines)}); shown.append(f"Run {n}, {len(lines)} console lines:\n\n```\n" + "\n".join(lines[:12]) + "\n```")
    return {"logs": logs, "backup": "taken before the first flash", "summary": f"{a.runs} runs of {a.seconds} s at {a.baud} baud: " + ", ".join(str(l["lines"]) for l in logs) + " console lines.",
            "detail": "The capture opens before the flash, so a line can come from the program that was on the board before; compare the times with the flash.\n\n" + "\n\n".join(shown)}


def add_parser(p):
    q = p("port")
    q.add_argument("project", help="the STM32CubeMX or CubeIDE project folder")
    q.add_argument("--to", metavar="BOARD", help="TI board id: " + ", ".join(BOARDS) + "; or auto, the best-ranked board of the fit table that this tool can build for")
    q.add_argument("--fit", action="store_true", help="only rank every board in the database for this project (FIT.md, fit.json); no build")
    q.add_argument("--out", help="where the image and the report go (default ./frl-port-<project>)")
    q.add_argument("--ioc", help="the CubeMX file, when the folder has more than one")
    q.add_argument("--opt", default="-O2", help="optimization for both builds (default -O2)")
    q.add_argument("--no-st-build", action="store_true", help="skip the ST-side build that the size comparison uses")
    q.add_argument("--try-suggested", action="store_true", help="apply the suggested changes to a copy of the affected files under <out>/try (the project is never edited) and run the check again; when every file then compiles, build the image from the copies; the report gives lines to change and the stage reached, before and after")
    q.add_argument("--patch-context", type=int, default=3, help="context lines in suggested.patch (default 3)")
    q.add_argument("--pin", action="append", metavar="ST=TI", help="put one of the project's GPIO pins on a TI pin of your choice, for example --pin PB9=PA10 (a software UART's TX on the probe's serial input); repeat for more")
    q.add_argument("--flash", action="store_true", help="back the board up, flash the image and capture the console")
    q.add_argument("--probe"); q.add_argument("--console"); q.add_argument("--baud", type=int, default=115200); q.add_argument("--seconds", type=int, default=10)
    q.add_argument("--runs", type=int, default=1, help="with --flash: flash and capture this many times (three for a result that is recorded)")
    q.add_argument("--boot-once", action="store_true", help="with --flash: the program prints only once at boot, so flash without the read-back verify that would cut that line")
    return q

COMMAND = "port"
run = port

if __name__ == "__main__":
    ap = argparse.ArgumentParser(prog="frl port", description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd")
    add_parser(lambda name: sub.add_parser(name))
    sys.exit(port(ap.parse_args(["port", *sys.argv[1:]])))
