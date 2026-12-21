#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-3-Clause
"""Turn a crashdump record (the one hex line the firmware prints) and the firmware's ELF file into a readable report.

  crashdump_decode.py --elf firmware.out "CD1:43525348..."      the line as an argument
  crashdump_decode.py --elf firmware.out --file console.log      the first CD1: line found in a file ("-" is standard input)
  crashdump_decode.py --elf firmware.out --json LINE             the same, as JSON (used by the tests)

The record layout is crashdump.h's (version 2 on a Cortex-M0+, version 3 on a Cortex-M33; version 1 has version 2's
layout but its id word is not tied to the ELF).
The build id in the record (word 2) must equal the 32-bit const `crashdump_build_id` in the ELF. If it differs the decoder prints one line
naming both ids and exits 3, with no function names. A version 1 record, or an ELF with no such symbol, exits 4 unless --allow-unverified
is given (a WARNING line is printed first). Exit codes: 0 good, 1 CRC bad, 2 cannot read the record or ELF, 3 wrong ELF, 4 cannot be verified.
 Function names come from the ELF symbol table, read here with no other tool.
File and line come from, in order: --addr2line TOOL (a GNU or LLVM addr2line or llvm-symbolizer), the first of those found on PATH,
or --objdump TOOL (TI's tiarmobjdump or any llvm-objdump, which prints lines with -l). With none of them the report has names only.

The backtrace is best effort: a stack word is listed when it is a Thumb address inside a function and the instruction before it is a
call (BL or BLX). It can miss a frame, and it can list a stale return address left on the stack by an earlier call. It is not an unwind.
"""
import argparse
import json
import os
import re
import shutil
import struct
import subprocess
import sys
import zlib

MAGIC = 0x43525348
VERSION = 2
OLD_VERSIONS = (1,)           # same layout, but the id word was typed in by the application: it cannot be checked against an ELF
ID_SYMBOL = "crashdump_build_id"
NAMES = ["magic", "version_len", "build_id", "kind", "boot_cause", "flags", "msp", "psp",
         "r0", "r1", "r2", "r3", "r12", "lr", "pc", "xpsr",
         "r4", "r5", "r6", "r7", "r8", "r9", "r10", "r11",
         "exc_return", "handler_cycles", "fault_sp", "nstack"]
STACK0 = len(NAMES)          # index of the first stack word in versions 1 and 2
V8M_VERSION = 3               # Cortex-M33: six more words before the stack words
V8M_NAMES = ["cfsr", "hfsr", "mmfar", "bfar", "msplim", "psplim"]
# CFSR bits of ARMv8-M Mainline: (bit, name, what it means)
CFSR = [(0, "IACCVIOL", "instruction fetch from memory the MPU does not allow"), (1, "DACCVIOL", "data access the MPU does not allow"),
        (3, "MUNSTKERR", "MPU fault while returning from an exception"), (4, "MSTKERR", "MPU fault while pushing the exception frame"),
        (5, "MLSPERR", "MPU fault while saving FPU registers"), (7, "MMARVALID", None),
        (8, "IBUSERR", "instruction fetch from an address that does not answer"), (9, "PRECISERR", "data access to an address that does not answer"),
        (10, "IMPRECISERR", "a buffered write to an address that does not answer; pc is some instructions later"),
        (11, "UNSTKERR", "bus fault while returning from an exception"), (12, "STKERR", "bus fault while pushing the exception frame"),
        (13, "LSPERR", "bus fault while saving FPU registers"), (15, "BFARVALID", None),
        (16, "UNDEFINSTR", "undefined instruction"), (17, "INVSTATE", "jump to an address with bit 0 clear (often a null or damaged function pointer)"),
        (18, "INVPC", "bad exception return"), (19, "NOCP", "FPU or coprocessor instruction while it is switched off"),
        (20, "STKOF", "stack overflow: the stack pointer reached its limit register"),
        (24, "UNALIGNED", "unaligned access"), (25, "DIVBYZERO", "division by zero")]
KINDS = {1: "HardFault", 2: "NMI", 3: "soft fault (crashdump_soft_fault)"}
FLAGS = [(0, "FRAME_OK", "the stacked frame was read"),
         (1, "USED_PSP", "the faulting code was on the process stack"),
         (2, "STACK_OK", "stack words were copied"),
         (3, "SP_BELOW", "stack pointer below the registered stack limit: stack overflow"),
         (4, "SP_OUTSIDE", "stack pointer outside RAM: the stack is gone"),
         (5, "TRUNCATED", "fewer stack words than asked for: end of RAM reached"),
         (6, "NO_BOUNDS", "the fault came before crashdump_init: RAM bounds unknown, no frame or stack was read"),
         (7, "FP_FRAME", "the frame also held the FPU registers"),
         (8, "NOT_PUSHED", "the hardware could not push the frame: pc, lr and r0 to r3 are lost; the stack words start at the stack pointer")]


class DecodeError(Exception):
    pass


class BuildIdError(DecodeError):
    """The record cannot be tied to the ELF. code 3: the ids differ (wrong ELF); code 4: no id on one side (unverifiable)."""
    def __init__(self, msg, code):
        super().__init__(msg)
        self.code = code


def parse_line(text):
    """Find 'CD1:<hex>' in text and return the list of 32-bit words. Raises DecodeError."""
    m = re.search(r"CD1:([0-9A-Fa-f]+)", text)
    if not m:
        raise DecodeError("no 'CD1:' record found")
    h = m.group(1)
    if len(h) % 8:
        raise DecodeError("hex length %d is not a multiple of 8 (a character was lost on the serial line?)" % len(h))
    return [int(h[i:i + 8], 16) for i in range(0, len(h), 8)]


def crc_of(words):
    return zlib.crc32(b"".join(struct.pack("<I", w) for w in words)) & 0xFFFFFFFF


def parse_record(words):
    """Check magic, length, version and CRC; return a dict of the named words plus 'stack' (list) and 'crc_ok'."""
    if len(words) < STACK0 + 1:
        raise DecodeError("record too short: %d words" % len(words))
    if words[0] != MAGIC:
        raise DecodeError("bad magic 0x%08x" % words[0])
    ver, n = words[1] >> 16, words[1] & 0xFFFF
    if ver not in (VERSION, V8M_VERSION) and ver not in OLD_VERSIONS:
        raise DecodeError("record version %d, this decoder reads versions %s" % (ver, ", ".join(str(v) for v in OLD_VERSIONS + (VERSION, V8M_VERSION))))
    if n != len(words):
        raise DecodeError("record says %d words, line has %d" % (n, len(words)))
    names = NAMES + (V8M_NAMES if ver == V8M_VERSION else [])
    stack0 = len(names)
    if len(words) < stack0 + 1:
        raise DecodeError("record too short: %d words" % len(words))
    r = {k: words[i] for i, k in enumerate(names)}
    ns = words[STACK0 - 1]
    cap = len(words) - stack0 - 1
    if ns > cap:
        raise DecodeError("nstack %d larger than the %d stack slots" % (ns, cap))
    r["stack"] = words[stack0:stack0 + ns]
    r["crc"] = words[-1]
    r["crc_ok"] = crc_of(words[:-1]) == words[-1]
    r["nwords"] = len(words)
    r["version"] = ver
    return r


# ---------------------------------------------------------------- ELF (32-bit little endian), symbols and code bytes only
class Elf:
    def __init__(self, path):
        self.path = path
        with open(path, "rb") as fh:
            d = fh.read()
        if d[:4] != b"\x7fELF" or d[4] != 1 or d[5] != 1:
            raise DecodeError("%s is not a 32-bit little-endian ELF file" % path)
        self.data = d
        (_, _, _, _, _, shoff, _, _, _, _, shentsize, shnum, shstrndx) = struct.unpack_from("<HHIIIIIHHHHHH", d, 16)
        self.sections = []
        for i in range(shnum):
            (name, typ, flags, addr, off, size, link, info, align, entsize) = struct.unpack_from("<IIIIIIIIII", d, shoff + i * shentsize)
            self.sections.append(dict(name=name, type=typ, flags=flags, addr=addr, off=off, size=size, link=link, entsize=entsize))
        self.funcs = []     # (start, size, name), start without the Thumb bit
        for s in self.sections:
            if s["type"] == 2:   # SHT_SYMTAB
                strsec = self.sections[s["link"]]
                for k in range(s["size"] // 16):
                    (nm, val, sz, info, other, shndx) = struct.unpack_from("<IIIBBH", d, s["off"] + k * 16)
                    if (info & 0xF) in (0, 2) and shndx not in (0, 0xFFF1) and shndx < len(self.sections):
                        sec = self.sections[shndx]
                        if not (sec["flags"] & 4):      # SHF_EXECINSTR
                            continue
                        e = d.index(b"\0", strsec["off"] + nm)
                        name = d[strsec["off"] + nm:e].decode("latin1")
                        if name and not name.startswith("$"):
                            self.funcs.append((val & ~1, sz, name))
        self.funcs.sort()
        self.build_id = self._read_symbol_word(d, ID_SYMBOL)
        self.code = [(s["addr"], s["off"], s["size"]) for s in self.sections if (s["flags"] & 4) and s["type"] == 1 and s["size"]]

    def _read_symbol_word(self, d, wanted):
        """The 32-bit little-endian value of the data symbol `wanted` (read from the file bytes of its section), or None."""
        for s in self.sections:
            if s["type"] != 2:
                continue
            strsec = self.sections[s["link"]]
            for k in range(s["size"] // 16):
                (nm, val, sz, info, other, shndx) = struct.unpack_from("<IIIBBH", d, s["off"] + k * 16)
                if (info & 0xF) != 1 or sz != 4 or shndx == 0 or shndx >= len(self.sections):
                    continue
                e = d.index(b"\0", strsec["off"] + nm)
                if d[strsec["off"] + nm:e].decode("latin1") != wanted:
                    continue
                sec = self.sections[shndx]
                if sec["type"] != 1 or not (sec["addr"] <= val and val + 4 <= sec["addr"] + sec["size"]):
                    return None
                o = sec["off"] + val - sec["addr"]
                return struct.unpack_from("<I", d, o)[0]
        return None

    def func_at(self, addr):
        """(name, offset) of the function containing addr, or None."""
        best = None
        for start, size, name in self.funcs:
            if start <= addr and (addr < start + size or (size == 0 and addr - start < 0x40)):
                if best is None or start >= best[0]:
                    best = (start, name)
        return (best[1], addr - best[0]) if best else None

    def in_code(self, addr):
        return any(a <= addr < a + n for a, _, n in self.code)

    def read(self, addr, n):
        for a, off, size in self.code:
            if a <= addr and addr + n <= a + size:
                return self.data[off + addr - a: off + addr - a + n]
        return None

    def follows_call(self, ret):
        """True when the instruction(s) just before the return address ret (Thumb bit already removed) are a BL or a BLX register."""
        b = self.read(ret - 4, 4)
        if b:
            h1, h2 = struct.unpack("<HH", b)
            if (h1 & 0xF800) == 0xF000 and (h2 & 0xD000) == 0xD000:   # BL
                return True
        b = self.read(ret - 2, 2)
        if b:
            (h,) = struct.unpack("<H", b)
            if (h & 0xFF87) == 0x4780:                                # BLX Rm
                return True
        return False


# ---------------------------------------------------------------- file and line
class Lines:
    def __init__(self, elf, addr2line=None, objdump=None):
        self.elf = elf
        self.tool = None
        self.kind = None
        cand = [addr2line] if addr2line else [os.environ.get("CRASHDUMP_ADDR2LINE")] if os.environ.get("CRASHDUMP_ADDR2LINE") else \
            ["llvm-symbolizer", "arm-none-eabi-addr2line", "addr2line"]
        for c in cand:
            p = c and shutil.which(c)
            if p:
                self.tool, self.kind = p, "addr2line"
                break
        if not self.tool:
            for c in [objdump, os.environ.get("CRASHDUMP_OBJDUMP"), "tiarmobjdump", "llvm-objdump", "arm-none-eabi-objdump"]:
                p = c and shutil.which(c)
                if p:
                    self.tool, self.kind = p, "objdump"
                    break
        self.cache = {}

    def lookup(self, addr):
        """'path:line' for a code address (no Thumb bit), or None."""
        if addr in self.cache:
            return self.cache[addr]
        out = None
        try:
            if self.kind == "addr2line":
                if "symbolizer" in self.tool:
                    r = subprocess.run([self.tool, "--obj=" + self.elf.path, "0x%x" % addr], capture_output=True, text=True, timeout=30)
                    ls = [l for l in r.stdout.splitlines() if l.strip()]
                    out = ls[1] if len(ls) > 1 else None
                else:
                    r = subprocess.run([self.tool, "-e", self.elf.path, "0x%x" % addr], capture_output=True, text=True, timeout=30)
                    out = r.stdout.strip().splitlines()[0] if r.stdout.strip() else None
            elif self.kind == "objdump":
                r = subprocess.run([self.tool, "-d", "-l", "--no-show-raw-insn", "--start-address=0x%x" % addr,
                                    "--stop-address=0x%x" % (addr + 2), self.elf.path], capture_output=True, text=True, timeout=30)
                last = None
                for l in r.stdout.splitlines():
                    m = re.match(r"^;?\s*(/?\S+\.\w+:\d+)\s*$", l)
                    if m:
                        last = m.group(1)
                    elif re.match(r"^\s*%x:" % addr, l):
                        out = last
                        break
        except (OSError, subprocess.SubprocessError):
            out = None
        if out and (out.startswith("?") or out.endswith(":0") or out.endswith(":?")):
            out = None
        self.cache[addr] = out
        return out


def where(elf, lines, addr, is_return):
    """Description of a code address. For a return address (lr, a stack word) look up the call instruction just before it."""
    a = addr & ~1
    probe = a - 2 if is_return else a
    f = elf.func_at(probe) if elf else None
    if not f:
        return None
    ln = lines.lookup(probe) if lines else None
    return dict(function=f[0], offset=a - (probe - f[1]), line=ln)


def check_build_id(r, elf, allow_unverified=False):
    """Raise BuildIdError unless the record's id equals the ELF's. Returns a warning line when the check was skipped by allow_unverified, else None."""
    why = None
    if r["version"] in OLD_VERSIONS:
        why = "the record is format version %d, whose build id is not tied to the ELF (version %d is)" % (r["version"], VERSION)
    elif elf.build_id is None:
        why = "the ELF has no %s symbol, so this firmware was not built with a build id" % ID_SYMBOL
    elif elf.build_id != r["build_id"]:
        raise BuildIdError("wrong ELF: the record is from build id 0x%08x, this ELF is build id 0x%08x" % (r["build_id"], elf.build_id), 3)
    else:
        return None
    if not allow_unverified:
        raise BuildIdError("cannot verify the ELF: %s (use --allow-unverified to decode anyway)" % why, 4)
    return "WARNING: unverified: %s; the function names below may belong to another build" % why


def decode(words_or_line, elf_path=None, addr2line=None, objdump=None, allow_unverified=False):
    words = parse_line(words_or_line) if isinstance(words_or_line, str) else words_or_line
    r = parse_record(words)
    elf = Elf(elf_path) if elf_path else None
    warning = check_build_id(r, elf, allow_unverified) if elf else None
    lines = Lines(elf, addr2line, objdump) if elf else None
    out = dict(record=r, warning=warning, elf_build_id=elf.build_id if elf else None, flags=[n for b, n, _ in FLAGS if r["flags"] & (1 << b)],
               kind=KINDS.get(r["kind"], "kind %d" % r["kind"]), lines_tool=lines.tool if lines else None)
    frame_ok = bool(r["flags"] & 1)
    out["pc"] = where(elf, lines, r["pc"], False) if (elf and frame_ok and elf.in_code(r["pc"] & ~1)) else None
    out["lr"] = where(elf, lines, r["lr"], True) if (elf and frame_ok and (r["lr"] & 1) and elf.in_code(r["lr"] & ~1)) else None
    # best-effort backtrace: pc, lr, then call-return words found on the saved stack
    bt = []
    if elf and (frame_ok or r["flags"] & (1 << 8)):      # NOT_PUSHED: no pc or lr, but the stack words are good
        if out["pc"]:
            bt.append(dict(src="pc", addr=r["pc"], **out["pc"]))
        elif frame_ok:
            bt.append(dict(src="pc", addr=r["pc"], function=None, offset=None, line=None))
        if out["lr"]:
            bt.append(dict(src="lr", addr=r["lr"], **out["lr"]))
        for i, w in enumerate(r["stack"]):
            if (w & 1) and elf.in_code(w & ~1) and elf.follows_call(w & ~1):
                d = where(elf, lines, w, True)
                if d:
                    bt.append(dict(src="stack[%d]" % i, addr=w, **d))
    out["backtrace"] = bt
    return out


def _short(path):
    return path.rsplit("/", 1)[-1] if path else path


def report(d, elf_given=True, full_paths=False):
    sh = (lambda p: p) if full_paths else _short
    r = d["record"]
    L = []
    if d.get("warning"):
        L.append(d["warning"])
    L.append("crashdump record (format version %d): %s, build id 0x%08x%s, CRC %s" % (r["version"], d["kind"], r["build_id"],
             " (matches the ELF)" if d.get("elf_build_id") is not None and d["elf_build_id"] == r["build_id"] else "", "OK" if r["crc_ok"] else "BAD (the line is damaged; treat every value as suspect)"))
    L.append("boot reset cause before the fault: 0x%x   handler cycles (entry to before CRC): %d" % (r["boot_cause"], r["handler_cycles"]))
    L.append("flags: " + (", ".join(d["flags"]) if d["flags"] else "none"))
    if "cfsr" in r:
        why = [t for b, _, t in CFSR if t and r["cfsr"] & (1 << b)]
        L.append("reason: " + ("; ".join(why) if why else "none recorded"))
        if r["cfsr"] & (1 << 7):
            L.append("  address: 0x%08x" % r["mmfar"])
        if r["cfsr"] & (1 << 15):
            L.append("  address: 0x%08x" % r["bfar"])
        L.append("cfsr 0x%08x (%s)  hfsr 0x%08x  msplim 0x%08x  psplim 0x%08x" % (
            r["cfsr"], ", ".join(n for b, n, _ in CFSR if r["cfsr"] & (1 << b)) or "none", r["hfsr"], r["msplim"], r["psplim"]))
    for b, n, text in FLAGS:
        if r["flags"] & (1 << b) and n in ("SP_BELOW", "SP_OUTSIDE"):
            L.append("  %s: %s" % (n, text))
    if not r["flags"] & 1:
        L.append("The stacked frame could not be read: pc, lr and r0 to r3 below are not valid.")
    L.append("")
    for row in (["r0", "r1", "r2", "r3"], ["r4", "r5", "r6", "r7"], ["r8", "r9", "r10", "r11"], ["r12", "lr", "pc", "xpsr"]):
        L.append("  " + "  ".join("%-4s 0x%08x" % (k, r[k]) for k in row))
    L.append("  msp  0x%08x  psp  0x%08x  stack pointer of the faulting code 0x%08x  exc_return 0x%08x" % (r["msp"], r["psp"], r["fault_sp"], r["exc_return"]))
    if not (r["xpsr"] & (1 << 24)) and r["flags"] & 1:
        L.append("  xPSR Thumb bit is clear: the fault was an attempt to run ARM-state code (a branch to an address with bit 0 clear).")
    L.append("")
    for k in ("pc", "lr"):
        v = d[k]
        if v:
            L.append("%s -> %s+0x%x%s" % (k, v["function"], v["offset"], ("  " + sh(v["line"])) if v["line"] else ""))
        elif r["flags"] & 1:
            if d["lines_tool"] is None and not elf_given:
                L.append("%s -> (no ELF given)" % k)
            else:
                L.append("%s -> not inside any function%s" % (k, " (a jump to a bad address: read lr and the backtrace)" if k == "pc" else ""))
    if d["backtrace"]:
        L.append("")
        L.append("backtrace (best effort; a stack word counts when it is a Thumb address after a BL or BLX; stale words are possible):")
        for i, f in enumerate(d["backtrace"]):
            nm = ("%s+0x%x" % (f["function"], f["offset"])) if f["function"] else "?"
            L.append("  #%d %-10s 0x%08x  %s%s" % (i, f["src"], f["addr"], nm, ("  " + sh(f["line"])) if f.get("line") else ""))
    if r["stack"]:
        L.append("")
        L.append("stack words from 0x%08x up (%d):" % (r["fault_sp"], len(r["stack"])))
        for i in range(0, len(r["stack"]), 4):
            L.append("  %08x: " % (r["fault_sp"] + 4 * i) + " ".join("%08x" % w for w in r["stack"][i:i + 4]))
    return "\n".join(L)


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("line", nargs="?", help="the CD1: line; omit with --file")
    ap.add_argument("--file", help="read the first CD1: line from this file ('-' is standard input)")
    ap.add_argument("--elf", help="the firmware ELF (the .out file) for names, files and lines")
    ap.add_argument("--addr2line", help="addr2line or llvm-symbolizer to use for file and line")
    ap.add_argument("--objdump", help="objdump (tiarmobjdump or llvm-objdump) to use for file and line when no addr2line is found")
    ap.add_argument("--allow-unverified", action="store_true",
                    help="decode even when the record or the ELF has no build id to compare (version 1 record, or an ELF without crashdump_build_id); prints a WARNING line first")
    ap.add_argument("--json", action="store_true")
    ap.add_argument("--full-paths", action="store_true", help="print source paths in full (the default prints the file name only)")
    a = ap.parse_args(argv)
    if a.file:
        if a.file == "-":
            text = sys.stdin.read()
        else:
            with open(a.file, errors="replace") as fh:
                text = fh.read()
    elif a.line:
        text = a.line
    else:
        ap.error("give the CD1: line or --file")
    try:
        d = decode(text, a.elf, a.addr2line, a.objdump, a.allow_unverified)
    except BuildIdError as e:
        print("decode refused: %s" % e, file=sys.stderr)
        return e.code
    except DecodeError as e:
        print("decode error: %s" % e, file=sys.stderr)
        return 2
    if a.json:
        if d.get("warning"):
            print(d["warning"], file=sys.stderr)
        print(json.dumps(d, indent=1))
    else:
        print(report(d, bool(a.elf), a.full_paths))
    return 0 if d["record"]["crc_ok"] else 1


if __name__ == "__main__":
    sys.exit(main())
