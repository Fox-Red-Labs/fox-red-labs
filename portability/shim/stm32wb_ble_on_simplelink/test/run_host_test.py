#!/usr/bin/env python3
"""Builds and runs test/vctrl_host.c with the Mac's cc against ST's command serializers (ST_ROOT: the scratch clone from fetch.sh). Prints 'N checks, 0 failed'."""
import glob, os, subprocess, sys
HERE = os.path.dirname(os.path.abspath(__file__)); L = os.path.dirname(HERE)
root = os.environ["ST_ROOT"]        # the folder fetch.sh filled
wp = os.path.join(root, "wpan-wb", "ble", "core")
srcs = [os.path.join(wp, "auto", n) for n in ("ble_gap_aci.c", "ble_gatt_aci.c", "ble_hal_aci.c", "ble_hci_le.c", "ble_l2cap_aci.c", "ble_gen_aci.c")] + [os.path.join(wp, "template", "osal.c")]
out = os.path.join(os.environ.get("TMPDIR", "/tmp"), "vctrl_host")
cmd = ["cc", "-std=gnu11", "-w", "-DST_VC_HOST_TEST", "-D__STATIC_INLINE=static inline", "-D__PACKED_STRUCT=struct __attribute__((packed))", "-D__PACKED_UNION=union __attribute__((packed))", "-D__WEAK=__attribute__((weak))", "-o", out, os.path.join(HERE, "vctrl_host.c"), os.path.join(L, "st_vctrl.c"), *srcs,
       "-I" + L, "-I" + wp, "-I" + os.path.join(wp, "auto"), "-I" + os.path.join(wp, "template")]
r = subprocess.run(cmd, capture_output=True, text=True)
if r.returncode: print(r.stderr[:3000]); sys.exit(2)
r = subprocess.run([out], capture_output=True, text=True); print(r.stdout, end=""); sys.exit(r.returncode)
