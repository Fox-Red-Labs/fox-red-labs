#!/usr/bin/env python3
"""Run a board image's fb_run() in an instruction emulator on the Mac: no board, no probe.

  emulate.py <fb.out> --cpu m0plus|m33 [--ref <trace.bin from fb_host>] [--rows N] [--selfcheck] [--ieee-addsub] [--host-trig]

The linked image's flash contents are loaded as they would sit on the chip and fb_run() is called directly (it uses no
writable global, so start-up code and peripherals are not needed). Two things come out:
  1. the quaternion bits after every update, compared word for word with the Mac reference (--ref);
  2. instructions executed per update (timed passes minus the empty pass, as the board program does it), and for the
     Cortex-M0+ a cycle figure from Arm's published instruction timings for that core (single-cycle multiplier,
     memory with no wait states). That figure is a model, not a measurement: a board adds flash wait states.
--ieee-addsub (Cortex-M0+ images) is an experiment, not a benchmark run: every call of the image's soft-float add and
subtract is answered with the correctly rounded IEEE result instead, and only the bit comparison is printed. It shows
whether the result bits match the Mac once those two routines return IEEE results. --host-trig is the same kind of experiment for the
image's atan2f, sinf and cosf: each call is answered by the Mac's own math library.
Needs the Python packages unicorn and pyelftools. SPDX-License-Identifier: BSD-3-Clause"""
import argparse, json, struct, sys

from elftools.elf.elffile import ELFFile
from unicorn import Uc, UcError, UC_ARCH_ARM, UC_MODE_THUMB, UC_MODE_MCLASS, UC_HOOK_BLOCK, UC_HOOK_CODE
from unicorn import arm_const as A

ap = argparse.ArgumentParser()
ap.add_argument("image"); ap.add_argument("--cpu", choices=["m0plus", "m33"], required=True)
ap.add_argument("--ref"); ap.add_argument("--rows", type=int, default=1024); ap.add_argument("--selfcheck", action="store_true")
ap.add_argument("--ieee-addsub", action="store_true"); ap.add_argument("--host-trig", action="store_true")
args = ap.parse_args()

SCRATCH, SCRATCH_LEN = 0x60000000, 0x00400000  # stack, result, trace: memory of the emulator only
STACK_TOP, RESULT, TRACE, STOP = SCRATCH + 0x100000, SCRATCH + 0x100000, SCRATCH + 0x200000, SCRATCH + 0x3FF000
MODE9, MODE6, EMPTY, SUM = 0, 1, 2, 4

elf = ELFFile(open(args.image, "rb"))
syms = {s.name: s["st_value"] for s in elf.get_section_by_name(".symtab").iter_symbols() if s.name}
if "fb_run" not in syms:
    sys.exit("emulate: no fb_run symbol in the image")
uc = Uc(UC_ARCH_ARM, UC_MODE_THUMB | UC_MODE_MCLASS)
uc.ctl_set_cpu_model(A.UC_CPU_ARM_CORTEX_M0 if args.cpu == "m0plus" else A.UC_CPU_ARM_CORTEX_M33)
mapped = []
for seg in elf.iter_segments():
    if seg["p_type"] != "PT_LOAD" or seg["p_filesz"] == 0:
        continue
    lo, hi = seg["p_paddr"] & ~0xFFF, (seg["p_paddr"] + seg["p_memsz"] + 0xFFF) & ~0xFFF
    for a in range(lo, hi, 0x1000):
        if a not in mapped:
            uc.mem_map(a, 0x1000); mapped.append(a)
    uc.mem_write(seg["p_paddr"], seg.data())
uc.mem_map(SCRATCH, SCRATCH_LEN)
uc.mem_write(STOP, b"\xfe\xe7")  # b . : fb_run returns here


def ieee_swap(sign):
    """A hook for the first instruction of a soft-float add (sign 1) or subtract (sign -1): put the IEEE single result
    in r0 and return to the caller. The sum of two singles computed in double and then rounded to single is the
    correctly rounded single sum (53 bits is more than 2 x 24 + 2)."""
    def swap(_uc, _address, _size, _user):
        a, b = (struct.unpack("<f", struct.pack("<I", uc.reg_read(r)))[0] for r in (A.UC_ARM_REG_R0, A.UC_ARM_REG_R1))
        uc.reg_write(A.UC_ARM_REG_R0, struct.unpack("<I", struct.pack("<f", a + sign * b))[0])
        uc.reg_write(A.UC_ARM_REG_PC, uc.reg_read(A.UC_ARM_REG_LR) | 1)
        swapped[sign] += 1
    return swap


swapped = {1.0: 0, -1.0: 0}
if args.ieee_addsub:
    for fn, sign in (("__aeabi_fadd", 1.0), ("__aeabi_fsub", -1.0)):
        if fn not in syms:
            sys.exit(f"emulate: --ieee-addsub needs {fn} in the image (a soft-float build)")
        uc.hook_add(UC_HOOK_CODE, ieee_swap(sign), begin=syms[fn] & ~1, end=syms[fn] & ~1)


def trig_swap(fn, nargs):
    """A hook for the first instruction of the image's atan2f, sinf or cosf: answer with this machine's math library.
    Arguments and result are in s0 and s1 on the FPU core, in r0 and r1 on the soft-float core."""
    import ctypes
    f = getattr(ctypes.CDLL(None), fn); f.restype = ctypes.c_float; f.argtypes = [ctypes.c_float] * nargs
    regs = (A.UC_ARM_REG_S0, A.UC_ARM_REG_S1) if args.cpu == "m33" else (A.UC_ARM_REG_R0, A.UC_ARM_REG_R1)

    def swap(_uc, _address, _size, _user):
        xs = [struct.unpack("<f", struct.pack("<I", uc.reg_read(r) & 0xFFFFFFFF))[0] for r in regs[:nargs]]
        uc.reg_write(regs[0], struct.unpack("<I", struct.pack("<f", f(*xs)))[0])
        uc.reg_write(A.UC_ARM_REG_PC, uc.reg_read(A.UC_ARM_REG_LR) | 1)
        trig_calls[fn] += 1
    return swap


trig_calls = {"atan2f": 0, "sinf": 0, "cosf": 0}
if args.host_trig:
    for fn, nargs in (("atan2f", 2), ("sinf", 1), ("cosf", 1)):
        if fn not in syms:
            sys.exit(f"emulate: --host-trig needs {fn} in the image")
        uc.hook_add(UC_HOOK_CODE, trig_swap(fn, nargs), begin=syms[fn] & ~1, end=syms[fn] & ~1)


def enable_fpu():
    """Cortex-M33: give the code access to the FPU (CPACR CP10 and CP11), as the board's start-up code does."""
    for reg, val in ((A.UC_ARM_REG_C1_C0_2, 0xF << 20), (A.UC_ARM_REG_FPEXC, 0x40000000)):
        try:
            uc.reg_write(reg, uc.reg_read(reg) | val)
        except UcError:
            pass


def pop(x):
    return bin(x).count("1")


def cost_m0plus(hw):
    """Cycles of one 16-bit ARMv6-M instruction on a Cortex-M0+ (Arm's instruction timing table for that core);
    returns (cycles, True when it is a conditional branch: 1 cycle not taken, 2 taken)."""
    if hw & 0xF800 == 0x4800 or hw & 0xF000 == 0x5000 or hw & 0xE000 == 0x6000 or hw & 0xF000 in (0x8000, 0x9000):
        return 2, False                                  # every single load and store
    if hw & 0xFE00 == 0xB400:
        return 1 + pop(hw & 0x1FF), False                # PUSH
    if hw & 0xFE00 == 0xBC00:
        n = pop(hw & 0x1FF)
        return (3 + n if hw & 0x100 else 1 + n), False   # POP, POP with PC
    if hw & 0xF000 == 0xC000:
        return 1 + pop(hw & 0xFF), False                 # LDM, STM
    if hw & 0xF000 == 0xD000:
        return (1, True) if ((hw >> 8) & 0xF) < 14 else (1, False)
    if hw & 0xF800 == 0xE000 or hw & 0xFF00 == 0x4700:
        return 2, False                                  # B, BX, BLX
    if hw & 0xFF00 in (0x4400, 0x4600) and ((hw & 7) | ((hw >> 4) & 8)) == 15:
        return 2, False                                  # ADD PC, MOV PC
    return 1, False                                      # data processing, MULS (single-cycle multiplier), the rest


blocks = {}   # (address, size) -> (instructions, cycles without the last conditional branch's extra, ends in conditional)
count = {"instr": 0, "cycles": 0, "pending": None}


def decode_block(address, size):
    data = bytes(uc.mem_read(address, size))
    n = cyc = 0; cond = False; i = 0
    while i < size:
        hw = data[i] | (data[i + 1] << 8)
        if (hw >> 11) in (0b11101, 0b11110, 0b11111):    # 32-bit instruction
            cyc += 3; cond = False; i += 4               # ARMv6-M has only BL, MSR, MRS and the barriers: 3 cycles each
        else:
            c, cond = cost_m0plus(hw); cyc += c; i += 2
        n += 1
    return n, cyc, cond


def on_block(_uc, address, size, _user):
    if count["pending"] is not None and address != count["pending"]:
        count["cycles"] += 1                             # the conditional branch that ended the last block was taken
    b = blocks.get((address, size))
    if b is None:
        b = blocks[(address, size)] = decode_block(address, size)
    count["instr"] += b[0]; count["cycles"] += b[1]
    count["pending"] = address + size if b[2] else None


def on_code(_uc, _address, _size, _user):
    count["instr"] += 1


def call(mode, rows, trace, hook=None):
    uc.mem_write(RESULT, b"\0" * 32)
    for r, v in ((A.UC_ARM_REG_R0, mode), (A.UC_ARM_REG_R1, rows), (A.UC_ARM_REG_R2, RESULT), (A.UC_ARM_REG_R3, TRACE if trace else 0),
                 (A.UC_ARM_REG_SP, STACK_TOP), (A.UC_ARM_REG_LR, STOP | 1)):
        uc.reg_write(r, v)
    if args.cpu == "m33":
        enable_fpu()
    count.update(instr=0, cycles=0, pending=None)
    h = uc.hook_add(hook[0], hook[1]) if hook else None
    uc.ctl_flush_tb()  # code translated before the hook was added would run without it
    try:
        uc.emu_start(syms["fb_run"] | 1, STOP)
    finally:
        if h is not None:
            uc.hook_del(h)
            uc.ctl_flush_tb()
    res = struct.unpack("<8I", bytes(uc.mem_read(RESULT, 32)))
    tr = struct.unpack(f"<{rows * 4}I", bytes(uc.mem_read(TRACE, rows * 16))) if trace else None
    return {"updates": res[0], "checksum": res[1], "q": res[2:6], "sink": res[6], "instr": count["instr"], "cycles": count["cycles"]}, tr


out = {"image": args.image.split("out-work/")[-1], "cpu": args.cpu, "rows": args.rows}
try:
    r9, t9 = call(MODE9 | SUM, args.rows, True)
    r6, t6 = call(MODE6 | SUM, args.rows, True)
except UcError as e:
    out["error"] = f"emulator stopped: {e} at pc=0x{uc.reg_read(A.UC_ARM_REG_PC):08x}"
    print(json.dumps(out)); sys.exit(1)
out.update(sum9=f"{r9['checksum']:08x}", sum6=f"{r6['checksum']:08x}", q9=[f"{x:08x}" for x in r9["q"]], q6=[f"{x:08x}" for x in r6["q"]])
if args.ref:
    ref = open(args.ref, "rb").read()
    n = len(ref) // 32
    if args.rows > n:
        sys.exit("emulate: the reference trace is shorter than --rows")
    ref9 = struct.unpack(f"<{args.rows * 4}I", ref[: args.rows * 16])
    ref6 = struct.unpack(f"<{args.rows * 4}I", ref[n * 16: n * 16 + args.rows * 16])
    for name, got, want in (("9axis", t9 or (), ref9), ("6axis", t6 or (), ref6)):
        same = sum(1 for i in range(args.rows) if got[i * 4: i * 4 + 4] == want[i * 4: i * 4 + 4])
        first = next((i for i in range(args.rows) if got[i * 4: i * 4 + 4] != want[i * 4: i * 4 + 4]), None)
        worst = max(abs(struct.unpack("<f", struct.pack("<I", a))[0] - struct.unpack("<f", struct.pack("<I", b))[0]) for a, b in zip(got, want))
        out[f"updates_equal_bits_{name}"] = same
        out[f"first_different_update_{name}"] = first
        out[f"largest_difference_{name}"] = worst
if args.ieee_addsub or args.host_trig:  # an experiment: the bit comparison only, no counts
    if args.ieee_addsub:
        out.update(ieee_addsub=True, add_calls_answered=swapped[1.0], subtract_calls_answered=swapped[-1.0])
    if args.host_trig:
        out.update(host_trig=True, trig_calls_answered=trig_calls)
    print(json.dumps(out)); sys.exit(0)
hook = (UC_HOOK_BLOCK, on_block)
# the board program's arithmetic: start-up cost from the first 256 rows, steady cost from rows 512 to 1,023
runs = {(k, n): call(m, n, False, hook)[0] for k, m in (("9axis", MODE9), ("6axis", MODE6), ("empty", EMPTY)) for n in (256, 512, 1024)}
for unit in ("instr", "cycles"):
    if unit == "cycles" and args.cpu != "m0plus":
        continue
    name = "instructions" if unit == "instr" else "model_cycles"
    empty = runs[("empty", 1024)][unit] - runs[("empty", 512)][unit]
    for k in ("9axis", "6axis"):
        out[f"{name}_per_update_startup_{k}"] = round((runs[(k, 256)][unit] - runs[("empty", 256)][unit]) / 256, 1)
        out[f"{name}_per_update_steady_{k}"] = round((runs[(k, 1024)][unit] - runs[(k, 512)][unit] - empty) / 512, 1)
out["instructions_per_row_empty_loop"] = round(runs[("empty", 1024)]["instr"] / 1024, 1)
if args.selfcheck:  # the block counter against a count of every single instruction, on a short run
    a = call(MODE9, 16, False, hook)[0]["instr"]
    b = call(MODE9, 16, False, (UC_HOOK_CODE, on_code))[0]["instr"]
    # Cortex-M0+: the two must agree. Cortex-M33: single-stepping does not see an instruction that an IT block skips,
    # the block count does (the core still spends a cycle on it), so the block count is the larger one.
    out["selfcheck_block_count"], out["selfcheck_single_step_count"] = a, b
    out["selfcheck_ok"] = (a == b) if args.cpu == "m0plus" else (0 <= a - b <= a // 50)
print(json.dumps(out))
