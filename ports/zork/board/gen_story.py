#!/usr/bin/env python3
"""Turn a Z-machine story file into a C array (zstory.c) and a header with the size of its dynamic memory (zstory_cfg.h).
  gen_story.py <story.z3> <out-dir>"""
import os, sys
d = open(sys.argv[1], "rb").read(); out = sys.argv[2]
assert d[0] == 3, "version 3 story files only"
dyn = (d[14] << 8) | d[15]                      # static-memory address in the header = bytes of dynamic memory
with open(os.path.join(out, "zstory.c"), "w") as f:
    f.write("/* generated from %s by gen_story.py: %d bytes */\n" % (os.path.basename(sys.argv[1]), len(d)))
    f.write("const unsigned int zstory_len = %d;\n__attribute__((aligned(4))) const unsigned char zstory_rom[%d] = {\n" % (len(d), len(d)))
    for i in range(0, len(d), 16):
        f.write(",".join("0x%02x" % b for b in d[i:i + 16]) + ",\n")
    f.write("};\n")
with open(os.path.join(out, "zstory_cfg.h"), "w") as f:
    f.write("#define ZDYN_MAX %d   /* dynamic memory of this story, rounded up to 4 */\n#define ZSTORY_DYN_BYTES %d\n" % ((dyn + 3) & ~3, dyn))
print("story %d bytes, dynamic memory %d bytes" % (len(d), dyn))
