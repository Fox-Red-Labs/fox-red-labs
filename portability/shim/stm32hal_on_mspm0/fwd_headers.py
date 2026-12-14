#!/usr/bin/env python3
"""Writes one-line forwarder headers for ST header names that source files include (stm32g0xx_hal_uart.h,
stm32f4xx_ll_gpio.h, stm32g0xx_nucleo.h and the like), so they resolve to the shim's single header.
  fwd_headers.py <out-dir> <path>...   scans .c, .h and .cpp files under each path; a name that a scanned folder or include/ already has is skipped."""
import os, re, sys

HERE = os.path.dirname(os.path.abspath(__file__))
PAT = re.compile(r'#\s*include\s*[<"]((?:stm32[a-z0-9]{2,3}xx|stm32[a-z0-9]{2,3}x)(?:_(?:hal|ll|nucleo|discovery|eval|bsp)\w*)?\.h)[>"]')

VENDORED = re.compile(r"(?i)^(drivers|cmsis|middlewares|stm32\w+_hal_driver)$")      # ST's own library copies inside a project: the shim replaces them

FWD_BODY = '/* forwards ST header name to the MSPM0 shim */\n#include "stm32_hal_mspm0.h"\n'

def write(out, paths, body=None, have_dir=None):
    """body: text of each forwarder (default: include the MSPM0 shim header). have_dir: folder whose header names are
    never forwarded (default: the shim's include/). Both defaults reproduce the MSPM0 behavior."""
    have, want = set(os.listdir(have_dir or os.path.join(HERE, "include"))), set()
    for p in paths:
        for root, dirs, files in os.walk(p):
            vendored = any(VENDORED.match(x) for x in os.path.relpath(root, p).split(os.sep))
            if not vendored: have.update(f for f in files if f.endswith((".h", ".hpp")))
            for f in files:
                if f.endswith((".c", ".h", ".cpp", ".hpp")):
                    try: t = open(os.path.join(root, f), errors="replace").read()
                    except OSError: continue
                    want.update(PAT.findall(t))
    os.makedirs(out, exist_ok=True)
    for n in sorted(want - have):
        with open(os.path.join(out, n), "w") as fh:
            fh.write(body or FWD_BODY)
    return len(want - have)

if __name__ == "__main__":
    print(write(sys.argv[1], sys.argv[2:]))
