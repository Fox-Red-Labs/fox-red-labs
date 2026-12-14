#!/usr/bin/env python3
"""Writes one-line forwarder headers for the ST header names the BLE applications include (stm32wbxx_hal.h, stm32wbxx_ll_ipcc.h,
stm32wbxx_nucleo.h, stm32wbaxx_hal.h and the like), so they resolve to stm32wb_tiport.h. Reuses the scanner of the HAL layer's fwd_headers.py.
  wb_fwd_headers.py <out-dir> <path>...   scans .c and .h files under each path; a name that a scanned non-ST folder already has is skipped."""
import os, re, sys
HERE = os.path.dirname(os.path.abspath(__file__))
import importlib.util
_spec = importlib.util.spec_from_file_location("hal_fwd_headers", os.path.join(HERE, "..", "stm32hal_on_mspm0", "fwd_headers.py"))
base = importlib.util.module_from_spec(_spec); _spec.loader.exec_module(base)
base.PAT = re.compile(r'#\s*include\s*[<"]((?:stm32wb[a-z0-9_]*|stm32wba[a-z0-9_]*)\.h)[>"]')   # every ST header name of the two families, device headers (stm32wb55xx.h, stm32wb5mxx.h) included
BODY = '/* forwards an ST header name to the layer */\n#include "stm32wb_tiport.h"\n'
def write(out, paths):
    return base.write(out, paths, BODY, os.path.join(HERE, "include"))
if __name__ == "__main__":
    print(write(sys.argv[1], sys.argv[2:]))
