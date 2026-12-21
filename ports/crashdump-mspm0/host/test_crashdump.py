#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-3-Clause
"""Host tests for the crashdump kit: the C record builder, the decoder, and (when a build exists) the real firmware ELF.
Run: python3 ports/crashdump-mspm0/host/test_crashdump.py        (needs a C compiler named cc; the real-ELF test also needs a built image)"""
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import crashdump_decode as cd  # noqa: E402

KIT = os.path.join(HERE, "..", "crashdump")
DATA = os.path.join(HERE, "tests", "data")
_tmp = tempfile.mkdtemp(prefix="cdtest-")
HOST_BIN = os.path.join(_tmp, "host_record")


def build_host():
    if not shutil.which("cc"):
        return False
    r = subprocess.run(["cc", "-std=c11", "-Wall", "-DCRASHDUMP_HOST_TEST", "-I" + KIT, os.path.join(HERE, "host_record.c"), "-o", HOST_BIN],
                       capture_output=True, text=True)
    return r.returncode == 0


HAVE_HOST = build_host()


def slurp(path):
    with open(path) as f:
        return f.read()


def run_host(mode):
    return subprocess.run([HOST_BIN, mode], capture_output=True, text=True).stdout


def make_record(pc, lr, fault_sp=0x20207000, stack=(), flags=0x5, kind=1, xpsr=0x41000000, build_id=0xC0DE0001, version=2):
    """Build a record in Python with the same layout and CRC as the C code (independent of crashdump.c)."""
    w = [0] * (cd.STACK0 + 32 + 1)
    w[0] = cd.MAGIC
    w[1] = (version << 16) | len(w)
    w[2] = build_id
    w[3] = kind
    w[5] = flags
    w[cd.NAMES.index("lr")] = lr
    w[cd.NAMES.index("pc")] = pc
    w[cd.NAMES.index("xpsr")] = xpsr
    w[cd.NAMES.index("fault_sp")] = fault_sp
    w[cd.NAMES.index("nstack")] = len(stack)
    for i, s in enumerate(stack):
        w[cd.STACK0 + i] = s
    w[-1] = cd.crc_of(w[:-1])
    return w


def write_elf(path, funcs, code, base=0x1000, build_id=0xC0DE0001):
    """A tiny 32-bit ARM ELF with one .text section at base and a symbol table. funcs: [(name, offset, size)] (Thumb bit set on the symbol).
    build_id: the value of the 4-byte const crashdump_build_id in a .rodata section at 0x2000, or None for an ELF without that symbol."""
    shstr = b"\0.text\0.symtab\0.strtab\0.shstrtab\0.rodata\0"
    strtab = b"\0"
    syms = [struct.pack("<IIIBBH", 0, 0, 0, 0, 0, 0)]
    for name, off, size in funcs:
        syms.append(struct.pack("<IIIBBH", len(strtab), (base + off) | 1, size, (1 << 4) | 2, 0, 1))
        strtab += name.encode() + b"\0"
    if build_id is not None:    # OBJECT symbol, 4 bytes, in section 5 (.rodata at 0x2000)
        syms.append(struct.pack("<IIIBBH", len(strtab), 0x2000, 4, (1 << 4) | 1, 0, 5))
        strtab += b"crashdump_build_id\0"
    rodata = struct.pack("<I", build_id or 0)
    symtab = b"".join(syms)
    off = 52
    parts = [("text", code), ("symtab", symtab), ("strtab", strtab), ("shstr", shstr), ("rodata", rodata)]
    offs, blob = {}, b""
    for n, b in parts:
        offs[n] = off + len(blob)
        blob += b + b"\0" * ((-len(b)) % 4)
    shoff = off + len(blob)
    sh = [struct.pack("<10I", *([0] * 10)),
          struct.pack("<10I", 1, 1, 6, base, offs["text"], len(code), 0, 0, 2, 0),
          struct.pack("<10I", 7, 2, 0, 0, offs["symtab"], len(symtab), 3, 1, 4, 16),
          struct.pack("<10I", 15, 3, 0, 0, offs["strtab"], len(strtab), 0, 0, 1, 0),
          struct.pack("<10I", 23, 3, 0, 0, offs["shstr"], len(shstr), 0, 0, 1, 0),
          struct.pack("<10I", 33, 1, 2, 0x2000, offs["rodata"], 4, 0, 0, 4, 0)]
    hdr = b"\x7fELF" + bytes([1, 1, 1, 0]) + b"\0" * 8 + struct.pack("<HHIIIIIHHHHHH", 2, 40, 1, base | 1, 0, shoff, 0x5000000, 52, 0, 0, 40, 6, 4)
    with open(path, "wb") as fh:
        fh.write(hdr + blob + b"".join(sh))


# caller at 0x1000..0x1020: a BL (f000 f808) ends at 0x1014 ; callee at 0x1020..0x1030
CODE = bytes(0x10 * 4) + b"\0" * 0
CODE = bytearray(0x30)
CODE[0x10:0x14] = struct.pack("<HH", 0xF000, 0xF808)       # BL: the return address is 0x1014
CODE[0x28:0x2A] = struct.pack("<H", 0xDE00)                # UDF in callee
CODE = bytes(CODE)


class CortexM33Tests(unittest.TestCase):
    """The version 3 record: six status words before the stack words. The handler itself runs in QEMU: board/m33/run_qemu.py."""
    def words(self, cfsr=0, flags=0x5, pc=0x1028, lr=0x1015, stack=(), bfar=0):
        w = make_record(pc, lr, stack=(), flags=flags, version=3)[:cd.STACK0]
        w += [cfsr, 0x40000000, 0x11111111, bfar, 0x20000400, 0] + (list(stack) + [0] * 32)[:32]
        w[1] = (3 << 16) | (len(w) + 1); w[cd.STACK0 - 1] = len(stack)
        return w + [cd.crc_of(w)]

    def elf(self):
        p = os.path.join(_tmp, "m33.elf")
        write_elf(p, [("caller", 0, 0x20), ("callee", 0x20, 0x10)], CODE)
        return p

    def test_c_record_has_the_status_words(self):
        if not HAVE_HOST:
            self.skipTest("no C compiler")
        b = os.path.join(_tmp, "host_m33")
        subprocess.run(["cc", "-std=c11", "-Wall", "-DCRASHDUMP_HOST_TEST", "-DCRASHDUMP_V8M=1", "-I" + KIT, os.path.join(HERE, "host_record.c"), "-o", b], check=True)
        r = cd.parse_record(cd.parse_line(subprocess.run([b, "frame"], capture_output=True, text=True).stdout))
        self.assertEqual((r["version"], r["crc_ok"], len(r["stack"]), r["stack"][0], r["cfsr"]), (3, True, 32, 0xA0000000, 0))

    def test_reason_and_address_are_printed(self):
        d = cd.decode(self.words(cfsr=0x8200, bfar=0x60000000), self.elf()); t = cd.report(d)
        self.assertIn("reason: data access to an address that does not answer", t)
        self.assertIn("address: 0x60000000", t)
        self.assertEqual(d["pc"]["function"], "callee")

    def test_overflow_without_a_frame_is_named_from_the_stack(self):
        d = cd.decode(self.words(cfsr=1 << 20, flags=0x10C, pc=0, lr=0, stack=(7, 0x1015, 9)), self.elf())
        self.assertIsNone(d["pc"])
        self.assertEqual([(b["src"], b["function"]) for b in d["backtrace"]], [("stack[1]", "caller")])
        self.assertIn("stack overflow", cd.report(d))

    def test_wrong_elf_is_refused(self):
        p = os.path.join(_tmp, "m33-other.elf")
        write_elf(p, [("caller", 0, 0x20)], CODE, build_id=1)
        with self.assertRaises(cd.BuildIdError) as e:
            cd.decode(self.words(), p)
        self.assertEqual(e.exception.code, 3)


class RecordTests(unittest.TestCase):
    def test_saved_record_still_matches_c_output(self):
        if not HAVE_HOST:
            self.skipTest("no C compiler")
        self.assertEqual(run_host("frame"), slurp(os.path.join(DATA, "record_frame.txt")))
        self.assertEqual(run_host("noframe"), slurp(os.path.join(DATA, "record_noframe.txt")))

    def test_c_lifecycle(self):
        if not HAVE_HOST:
            self.skipTest("no C compiler")
        r = subprocess.run([HOST_BIN, "lifecycle"], capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stdout)
        self.assertEqual(r.stdout.count("PASS"), 4)

    def test_c_bounds_before_init(self):
        if not HAVE_HOST:
            self.skipTest("no C compiler")
        r = subprocess.run([HOST_BIN, "bounds"], capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stdout)
        self.assertEqual(r.stdout.count("PASS"), 4)

    def test_c_keep_first_record(self):
        if not HAVE_HOST:
            self.skipTest("no C compiler")
        r = subprocess.run([HOST_BIN, "keepfirst"], capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stdout)
        self.assertEqual(r.stdout.count("PASS"), 3)

    def test_saved_record_fields_and_crc(self):
        words = cd.parse_line(slurp(os.path.join(DATA, "record_frame.txt")))
        r = cd.parse_record(words)
        self.assertTrue(r["crc_ok"])
        self.assertEqual((r["r0"], r["r3"], r["r12"], r["lr"], r["pc"], r["xpsr"]), (0x10, 0x13, 0x1C, 0x1A5, 0, 0x41000000))
        self.assertEqual((r["r4"], r["r11"]), (4, 11))
        self.assertEqual(len(r["stack"]), 32)
        self.assertEqual(r["stack"][5], 0xA0000005)
        self.assertEqual(r["handler_cycles"], 1234)
        self.assertEqual(r["fault_sp"], 0x20207920)
        # same CRC as a plain zlib crc32 over the little-endian bytes (what the C nibble table computes)
        self.assertEqual(r["crc"], zlib.crc32(b"".join(struct.pack("<I", w) for w in words[:-1])) & 0xFFFFFFFF)

    def test_damaged_line_is_reported(self):
        if not HAVE_HOST:
            self.skipTest("no C compiler")
        r = cd.parse_record(cd.parse_line(run_host("damaged")))
        self.assertFalse(r["crc_ok"])

    def test_bad_inputs(self):
        with self.assertRaises(cd.DecodeError):
            cd.parse_line("nothing here")
        with self.assertRaises(cd.DecodeError):
            cd.parse_line("CD1:1234567")                       # a lost character
        with self.assertRaises(cd.DecodeError):
            cd.parse_record([0xDEADBEEF] * 70)                 # bad magic
        w = make_record(0, 0)
        with self.assertRaises(cd.DecodeError):
            cd.parse_record(w[:-3])                            # length mismatch

    def test_noframe_record_says_stack_gone(self):
        text = slurp(os.path.join(DATA, "record_noframe.txt"))
        d = cd.decode(text)
        rep = cd.report(d, False)
        self.assertIn("SP_OUTSIDE", rep)
        self.assertIn("could not be read", rep)
        self.assertIn("CRC OK", rep)

    def test_line_embedded_in_console_noise(self):
        line = slurp(os.path.join(DATA, "record_frame.txt")).strip()
        words = cd.parse_line("BOOT rc=0x1d pending=1\r\n" + line + "\r\nCYC 3000\r\nREADY\r\n")
        self.assertEqual(len(words), 61)


class ElfTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.elf = os.path.join(_tmp, "small.elf")
        write_elf(cls.elf, [("caller", 0x00, 0x20), ("callee", 0x20, 0x10)], CODE)

    def test_function_names_pc_lr_and_backtrace(self):
        # a fault inside callee (pc 0x1028), called from caller (lr 0x1015), an older return address on the stack
        w = make_record(0x1028, 0x1015, stack=[0, 0x1015 + 0, 0x12345, 0x1015])
        d = cd.decode(w, self.elf)
        self.assertEqual(d["pc"]["function"], "callee")
        self.assertEqual(d["pc"]["offset"], 8)
        self.assertEqual(d["lr"]["function"], "caller")
        srcs = [f["src"] for f in d["backtrace"]]
        self.assertEqual(srcs[:2], ["pc", "lr"])
        self.assertIn("stack[1]", srcs)                         # 0x1015 follows the BL
        self.assertNotIn("stack[2]", srcs)                      # 0x12345 is not code
        self.assertNotIn("stack[0]", srcs)

    def test_stack_word_not_after_a_call_is_not_listed(self):
        w = make_record(0x1028, 0x1015, stack=[0x1023])         # inside callee, but the bytes before it are not a call
        d = cd.decode(w, self.elf)
        self.assertEqual([f["src"] for f in d["backtrace"]], ["pc", "lr"])

    def test_null_call_names_the_caller_through_lr(self):
        w = make_record(0x0, 0x1015, xpsr=0x01000000 & ~(1 << 24))
        d = cd.decode(w, self.elf)
        self.assertIsNone(d["pc"])
        self.assertEqual(d["lr"]["function"], "caller")
        rep = cd.report(d, True)
        self.assertIn("Thumb bit is clear", rep)
        self.assertIn("not inside any function", rep)

    def test_no_elf_still_prints_registers(self):
        rep = cd.report(cd.decode(make_record(0x1028, 0x1015)), False)
        self.assertIn("pc   0x00001028", rep)

    def test_cli_exit_codes(self):
        line = "CD1:" + "".join("%08x" % w for w in make_record(0x1028, 0x1015))
        ok = subprocess.run([sys.executable, os.path.join(HERE, "crashdump_decode.py"), "--elf", self.elf, line], capture_output=True, text=True)
        self.assertEqual(ok.returncode, 0, ok.stderr)
        self.assertIn("callee+0x8", ok.stdout)
        bad = subprocess.run([sys.executable, os.path.join(HERE, "crashdump_decode.py"), "CD1:00"], capture_output=True, text=True)
        self.assertEqual(bad.returncode, 2)


class BuildIdTests(unittest.TestCase):
    """The decoder refuses an ELF that is not the one that crashed (BUILD-ID.md)."""

    @classmethod
    def setUpClass(cls):
        funcs = [("caller", 0x00, 0x20), ("callee", 0x20, 0x10)]
        cls.same = os.path.join(_tmp, "id_same.elf")
        write_elf(cls.same, funcs, CODE, build_id=0xA1B2C3D4)
        cls.changed = os.path.join(_tmp, "id_changed.elf")            # built from changed source: another id (and here other code)
        write_elf(cls.changed, funcs, CODE[:0x28] + struct.pack("<H", 0xDE01) + CODE[0x2A:], build_id=0x0BADF00D)
        cls.noid = os.path.join(_tmp, "id_none.elf")
        write_elf(cls.noid, funcs, CODE, build_id=None)
        cls.tool = os.path.join(HERE, "crashdump_decode.py")

    def line(self, **kw):
        return "CD1:" + "".join("%08x" % w for w in make_record(0x1028, 0x1015, **kw))

    def cli(self, elf, line, *opts):
        return subprocess.run([sys.executable, self.tool, "--elf", elf, *opts, line], capture_output=True, text=True)

    def test_matching_elf_decodes(self):
        r = self.cli(self.same, self.line(build_id=0xA1B2C3D4))
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn("callee+0x8", r.stdout)
        self.assertIn("format version 2", r.stdout)
        self.assertIn("matches the ELF", r.stdout)
        self.assertNotIn("WARNING", r.stdout)

    def test_elf_from_changed_source_is_refused(self):
        r = self.cli(self.changed, self.line(build_id=0xA1B2C3D4))
        self.assertEqual(r.returncode, 3)
        self.assertEqual(r.stdout, "")                                  # no report, so no function names
        self.assertEqual(len(r.stderr.strip().splitlines()), 1)
        self.assertIn("0xa1b2c3d4", r.stderr)
        self.assertIn("0x0badf00d", r.stderr)
        self.assertNotIn("callee", r.stderr + r.stdout)
        with self.assertRaises(cd.BuildIdError):
            cd.decode(make_record(0x1028, 0x1015, build_id=0xA1B2C3D4), self.changed)

    def test_flipped_id_bit_is_refused(self):
        words = make_record(0x1028, 0x1015, build_id=0xA1B2C3D4 ^ 0x00010000)     # CRC is recomputed: a clean record of another build
        r = self.cli(self.same, "CD1:" + "".join("%08x" % w for w in words))
        self.assertEqual(r.returncode, 3)
        self.assertEqual(r.stdout, "")
        # a flipped bit with the old CRC left in place is a damaged line, still refused (id differs first)
        w2 = make_record(0x1028, 0x1015, build_id=0xA1B2C3D4)
        w2[2] ^= 1
        r = self.cli(self.same, "CD1:" + "".join("%08x" % w for w in w2))
        self.assertEqual(r.returncode, 3)

    def test_old_format_record_refused_then_accepted_with_option(self):
        line = self.line(build_id=0xA1B2C3D4, version=1)
        r = self.cli(self.same, line)
        self.assertEqual(r.returncode, 4)
        self.assertEqual(r.stdout, "")
        self.assertIn("format version 1", r.stderr)
        r = self.cli(self.same, line, "--allow-unverified")
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertTrue(r.stdout.startswith("WARNING: unverified"), r.stdout[:80])
        self.assertIn("format version 1", r.stdout)
        self.assertIn("callee+0x8", r.stdout)

    def test_elf_without_id_symbol_refused_then_accepted_with_option(self):
        line = self.line()
        r = self.cli(self.noid, line)
        self.assertEqual(r.returncode, 4)
        self.assertEqual(r.stdout, "")
        self.assertIn("no crashdump_build_id", r.stderr)
        r = self.cli(self.noid, line, "--allow-unverified")
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertTrue(r.stdout.startswith("WARNING: unverified"))
        self.assertIn("callee+0x8", r.stdout)

    def test_allow_option_does_not_excuse_a_wrong_id(self):
        r = self.cli(self.changed, self.line(build_id=0xA1B2C3D4), "--allow-unverified")
        self.assertEqual(r.returncode, 3)
        self.assertEqual(r.stdout, "")

    def test_json_mode_refuses_too_and_warns_on_stderr(self):
        r = self.cli(self.changed, self.line(build_id=0xA1B2C3D4), "--json")
        self.assertEqual((r.returncode, r.stdout), (3, ""))
        r = self.cli(self.noid, self.line(), "--json", "--allow-unverified")
        self.assertEqual(r.returncode, 0)
        self.assertIn("WARNING", r.stderr)

    def test_no_elf_means_nothing_to_compare(self):
        r = subprocess.run([sys.executable, self.tool, self.line()], capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn("format version 2", r.stdout)

    def test_unknown_version_is_a_read_error(self):
        r = self.cli(self.same, self.line(version=9))
        self.assertEqual(r.returncode, 2)
        self.assertIn("version 9", r.stderr)

    def test_c_records_are_version_2(self):
        if not HAVE_HOST:
            self.skipTest("no C compiler")
        r = cd.parse_record(cd.parse_line(run_host("frame")))
        self.assertEqual(r["version"], 2)


REAL = os.environ.get("CRASHDUMP_TEST_ELF") or os.path.join(HERE, "..", "out-crashdump", "crashdump", "crashdump.out")


@unittest.skipUnless(os.path.exists(REAL), "no built firmware (run build.sh first, or set CRASHDUMP_TEST_ELF)")
class RealElfTests(unittest.TestCase):
    """The decoder against the example's real ELF: the four fault functions, and the source line of the marked statement."""

    @classmethod
    def setUpClass(cls):
        cls.elf = cd.Elf(REAL)
        cls.lines = cd.Lines(cls.elf)
        src = slurp(os.path.join(HERE, "..", "board", "main.c")).splitlines()
        cls.marker = {}
        for i, l in enumerate(src, 1):
            m = re.search(r"FAULT_LINE_(\d)", l)
            if m:
                cls.marker[int(m.group(1))] = i

    @property
    def bid(self):
        self.assertIsNotNone(self.elf.build_id, "the real ELF has no crashdump_build_id: rebuild it with the current build script")
        return self.elf.build_id

    def fn(self, name):
        for s, z, n in self.elf.funcs:
            if n == name:
                return s, z
        self.fail(name)

    def test_the_four_functions_exist(self):
        for n in ("fault_null_call", "fault_unaligned", "fault_undefined", "fault_recurse", "HardFault_Handler", "crashdump_capture"):
            self.fn(n)

    def test_undefined_instruction_line(self):
        s, z = self.fn("fault_undefined")
        code = self.elf.read(s, z)
        i = [k for k in range(0, len(code), 2) if code[k:k + 2] == b"\x00\xde"][0]
        d = cd.decode(make_record(s + i, 0x1, build_id=self.bid), REAL)
        self.assertEqual(d["pc"]["function"], "fault_undefined")
        if self.lines.tool:
            self.assertTrue(d["pc"]["line"].endswith("main.c:%d" % self.marker[3]), d["pc"]["line"])

    def test_null_call_return_address_line(self):
        # lr after "blx r?" inside fault_null_call: find the last BLX Rm in the function
        s, z = self.fn("fault_null_call")
        code = self.elf.read(s, z)
        ks = [k for k in range(0, len(code) - 1, 2) if (struct.unpack_from("<H", code, k)[0] & 0xFF87) == 0x4780]
        self.assertTrue(ks)
        ret = s + ks[-1] + 2
        d = cd.decode(make_record(0, ret | 1, xpsr=0, build_id=self.bid), REAL)
        self.assertEqual(d["lr"]["function"], "fault_null_call")
        if self.lines.tool:
            self.assertTrue(d["lr"]["line"].endswith("main.c:%d" % self.marker[1]), d["lr"]["line"])

    def test_recursion_backtrace_lists_repeated_frames(self):
        s, z = self.fn("fault_recurse")
        code = self.elf.read(s, z)
        bl = [k for k in range(0, len(code) - 3, 2) if (struct.unpack_from("<H", code, k)[0] & 0xF800) == 0xF000 and (struct.unpack_from("<H", code, k + 2)[0] & 0xD000) == 0xD000][0]
        ret = (s + bl + 4) | 1
        d = cd.decode(make_record(s + 4, ret, stack=[ret, 0x20, ret, 0x20, ret], build_id=self.bid), REAL)
        self.assertEqual([f["function"] for f in d["backtrace"]].count("fault_recurse"), 5)


if __name__ == "__main__":
    unittest.main(verbosity=2)
