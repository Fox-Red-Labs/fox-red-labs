#!/usr/bin/env python3
"""Call a Cortex-M0+ image's soft-float routines in the instruction emulator and compare each result with IEEE single
arithmetic (numpy float32, round to nearest even).

  tests/softfloat_vs_ieee.py <fb.out> [pairs per routine, default 20000]

Operands are drawn two ways: magnitudes like the benchmark's (1e-4 to 1e3, either sign), and any normal number. Pairs
with a subnormal operand or result are counted separately. Prints one JSON line per routine and operand kind. This is a
measurement, not a pass or fail test. Needs unicorn, pyelftools and numpy. SPDX-License-Identifier: BSD-3-Clause"""
import json, random, struct, sys

import numpy as np
from elftools.elf.elffile import ELFFile
from unicorn import Uc, UC_ARCH_ARM, UC_MODE_THUMB, UC_MODE_MCLASS
from unicorn import arm_const as A

image = sys.argv[1]
pairs = int(sys.argv[2]) if len(sys.argv) > 2 else 20000
elf = ELFFile(open(image, "rb"))
syms = {s.name: s["st_value"] for s in elf.get_section_by_name(".symtab").iter_symbols() if s.name}
uc = Uc(UC_ARCH_ARM, UC_MODE_THUMB | UC_MODE_MCLASS)
uc.ctl_set_cpu_model(A.UC_CPU_ARM_CORTEX_M0)
mapped = set()
for seg in elf.iter_segments():
    if seg["p_type"] != "PT_LOAD" or seg["p_filesz"] == 0:
        continue
    for a in range(seg["p_paddr"] & ~0xFFF, (seg["p_paddr"] + seg["p_memsz"] + 0xFFF) & ~0xFFF, 0x1000):
        if a not in mapped:
            uc.mem_map(a, 0x1000); mapped.add(a)
    uc.mem_write(seg["p_paddr"], seg.data())
SCRATCH = 0x60000000
STOP = SCRATCH + 0x3FF000
uc.mem_map(SCRATCH, 0x400000)
uc.mem_write(STOP, b"\xfe\xe7")


def call(fn, a, b):
    for r, v in ((A.UC_ARM_REG_R0, a), (A.UC_ARM_REG_R1, b), (A.UC_ARM_REG_SP, SCRATCH + 0x100000), (A.UC_ARM_REG_LR, STOP | 1)):
        uc.reg_write(r, v)
    uc.emu_start(syms[fn] | 1, STOP)
    return uc.reg_read(A.UC_ARM_REG_R0)


def bits(f):
    return struct.unpack("<I", struct.pack("<f", f))[0]


def value(u):
    return np.float32(struct.unpack("<f", struct.pack("<I", u))[0])


rng = random.Random(1)
TINY = 1.1754944e-38  # smallest normal single


def operand(kind):
    if kind == "benchmark-like":
        return np.float32(rng.choice((-1, 1)) * 10 ** rng.uniform(-4, 3))
    return value(rng.getrandbits(32))


OPS = {"__aeabi_fadd": lambda a, b: a + b, "__aeabi_fsub": lambda a, b: a - b, "__aeabi_fmul": lambda a, b: a * b, "__aeabi_fdiv": lambda a, b: a / b}
np.seterr(all="ignore")
for kind in ("benchmark-like", "any-normal"):
    for fn, op in OPS.items():
        if fn not in syms:
            print(json.dumps({"routine": fn, "operands": kind, "note": "not linked into this image"}))
            continue
        n = bad = off_by_one = zero_sign = sub = sub_bad = 0
        example = sub_example = None
        while n + sub < pairs:
            a, b = operand(kind), operand(kind)
            if not (np.isfinite(a) and np.isfinite(b)):
                continue
            want = np.float32(op(a, b))
            if not np.isfinite(want):
                continue
            got = call(fn, bits(a), bits(b))
            if any(0 < abs(float(x)) < TINY for x in (a, b, want)):
                sub += 1; sub_bad += got != bits(want)
                if got != bits(want) and sub_example is None:
                    sub_example = {"a": f"{bits(a):08x}", "b": f"{bits(b):08x}", "got": f"{got:08x}", "ieee": f"{bits(want):08x}"}
                continue
            n += 1
            if got != bits(want):
                bad += 1
                off_by_one += abs(int(got) - int(bits(want))) == 1
                zero_sign += (got ^ bits(want)) == 0x80000000 and (got & 0x7FFFFFFF) == 0
                if example is None:
                    example = {"a": f"{bits(a):08x}", "b": f"{bits(b):08x}", "got": f"{got:08x}", "ieee": f"{bits(want):08x}"}
        print(json.dumps({"routine": fn, "operands": kind, "normal_pairs": n, "different": bad, "different_by_one_unit_in_the_last_place": off_by_one, "different_only_in_the_sign_of_a_zero": zero_sign,
                          "first_example": example, "pairs_with_a_subnormal": sub, "of_those_different": sub_bad, "first_subnormal_example": sub_example}))
