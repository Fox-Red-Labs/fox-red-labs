#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright (c) 2026, rupolom
"""Put the S1G Thread layer into a checkout of TI's Matter release matter-v1.5-ti-1.1.

build.sh runs this on a copy-on-write overlay, so your checkout is not changed. Each edit
looks for its own marker first and stops if the text it expects is not there exactly once,
so it can run before every build.

Usage: python3 -I apply.py <matter root> <driver folder> <app folder>
  <driver folder>  cc1354p10/subghz of this repository
  <app folder>     relative to the root, e.g. examples/lighting-app/ti/cc13x4_26x4

The text this script inserts into Apache-2.0 files is Apache-2.0 too.
"""
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT, DRIVER, APP = sys.argv[1], sys.argv[2], sys.argv[3].rstrip("/")
SUBG = "examples/platform/ti/subg"
INC = "examples/platform/ti/cc13x4_26x4/project_include"
SYS = "examples/platform/ti/sysconfig"
# TI board name -> TI SysConfig file. A new board also goes into subg_platform.gni.
BOARDS = {"LP_EM_CC1354P10_6": "chip_cc1354p10_6", "LP_EM_CC1354P10_1": "chip_cc1354p10_1"}


def p(rel):
    return os.path.join(ROOT, rel)


def text(path):
    """The file with LF line ends: a clone made on Windows may hold CRLF, which git apply refuses."""
    return open(path, "rb").read().replace(b"\r\n", b"\n")


def edit(rel, marker, pairs, what):
    s = open(p(rel)).read()
    if marker in s:
        print(f"{what}: already applied")
        return
    for old, new in pairs:
        if s.count(old) != 1:
            sys.exit(f"{rel}: expected text not found exactly once: {old[:50]!r}")
        s = s.replace(old, new)
    open(p(rel), "w").write(s)
    print(f"{what}: applied")


def git_patch(path):
    name = os.path.basename(path)

    def git_apply(*args):
        return subprocess.run(["git", "-C", ROOT, "apply", *args, "-"], input=text(path), capture_output=True).returncode == 0

    if git_apply("--check", "-R"):
        print(f"{name}: already applied")
    elif git_apply():
        print(f"{name}: applied")
    else:
        sys.exit(f"{name}: does not apply to {ROOT}")


def copy(src, rel_dst):
    os.makedirs(os.path.dirname(p(rel_dst)), exist_ok=True)
    if not os.path.exists(p(rel_dst)) or text(src) != open(p(rel_dst), "rb").read():
        open(p(rel_dst), "wb").write(text(src))  # only when it changed, so ninja stays incremental


# ---- faults in TI's release that stop this build or this image ----
for f in ("0001-ot-ti-cc13x4-unused-variable.patch", "0002-cc13x4-no-heap4.patch"):
    git_patch(os.path.join(HERE, f))

edit("src/platform/ti/cc13xx_26xx/ThreadStackManagerImpl.cpp", "subg: free(NULL)", [
    ("static void ot_free(void * p_ptr)\n{\n    vPortFree(p_ptr);\n}\n",
     "static void ot_free(void * p_ptr)\n{\n"
     "    /* subg: free(NULL) must do nothing. The heap's brel(NULL) reads below address 0 inside\n"
     "     * vPortFree's critical section and hard-faults; mbedTLS frees a still-NULL DTLS cookie\n"
     "     * on the first HelloVerifyRequest, so the joiner froze the chip. */\n"
     "    if (p_ptr != NULL)\n    {\n        vPortFree(p_ptr);\n    }\n}\n"),
    ("    p_ptr = pvPortMalloc(n * size);\n\n    memset(p_ptr, 0, n * size);\n",
     "    p_ptr = pvPortMalloc(n * size);\n\n"
     "    if (p_ptr != NULL) /* subg: no memset on a failed allocation */\n    {\n        memset(p_ptr, 0, n * size);\n    }\n"),
], "ot_free/ot_calloc NULL checks")

edit("src/platform/ti/cc13xx_26xx/cc13x4_26x4/crypto/cc13x4_26x4-mbedtls-config.h", "subg: EC-JPAKE", [
    ("// #define MBEDTLS_ECJPAKE_C\n// #define MBEDTLS_KEY_EXCHANGE_ECJPAKE_ENABLED\n",
     "/* subg: EC-JPAKE for the MeshCoP joiner's DTLS handshake (software). Images that do not\n"
     " * use the joiner drop it at link time (--gc-sections). */\n"
     "#define MBEDTLS_ECJPAKE_C\n#define MBEDTLS_KEY_EXCHANGE_ECJPAKE_ENABLED\n"),
    ("#define MBEDTLS_SHA256_ALT\n",
     "/* subg: software SHA-256. With TI's SHA2 ALT every joiner handshake ended in a fatal alert\n"
     " * (40 or 47), cause not found; Matter commissioning and CASE work either way. */\n"
     "// #define MBEDTLS_SHA256_ALT\n"),
], "mbedTLS: EC-JPAKE on, software SHA-256")

# ---- S1G radio ----
# Radio priorities of Bluetooth LE and Thread: the values of TI's SDK table
# (source/ti/dmm/dmm_priority_ble_thread.c) in place of the Matter platform's own Thread rows.
edit("src/platform/ti/cc13xx_26xx/dmm_priority_ble_matter.c", "subg: SDK priority table", [
    ("    DMM_GLOBAL_PRIORITY(DMM_THREAD_TX_DATA, DMM_StackPNormal, 80),  DMM_GLOBAL_PRIORITY(DMM_THREAD_TX_DATA, DMM_StackPHigh, 180),\n    DMM_GLOBAL_PRIORITY(DMM_THREAD_TX_DATA, DMM_StackPUrgent, 240),\n",
     "    /* subg: SDK priority table (dmm_priority_ble_thread.c): TX_DATA 150/200/240, polls 100/200/230, RX_IDLE urgent 175 */\n    DMM_GLOBAL_PRIORITY(DMM_THREAD_TX_DATA, DMM_StackPNormal, 150),  DMM_GLOBAL_PRIORITY(DMM_THREAD_TX_DATA, DMM_StackPHigh, 200),\n    DMM_GLOBAL_PRIORITY(DMM_THREAD_TX_DATA, DMM_StackPUrgent, 240),\n"),
    ("    DMM_GLOBAL_PRIORITY(DMM_THREAD_TX_POLL, DMM_StackPNormal, 90),  DMM_GLOBAL_PRIORITY(DMM_THREAD_TX_POLL, DMM_StackPHigh, 190),\n    DMM_GLOBAL_PRIORITY(DMM_THREAD_TX_POLL, DMM_StackPUrgent, 215),\n",
     "    DMM_GLOBAL_PRIORITY(DMM_THREAD_TX_POLL, DMM_StackPNormal, 100),  DMM_GLOBAL_PRIORITY(DMM_THREAD_TX_POLL, DMM_StackPHigh, 200),\n    DMM_GLOBAL_PRIORITY(DMM_THREAD_TX_POLL, DMM_StackPUrgent, 230),\n"),
    ("    DMM_GLOBAL_PRIORITY(DMM_THREAD_RX_POLL, DMM_StackPNormal, 90),  DMM_GLOBAL_PRIORITY(DMM_THREAD_RX_POLL, DMM_StackPHigh, 190),\n    DMM_GLOBAL_PRIORITY(DMM_THREAD_RX_POLL, DMM_StackPUrgent, 215),\n",
     "    DMM_GLOBAL_PRIORITY(DMM_THREAD_RX_POLL, DMM_StackPNormal, 100),  DMM_GLOBAL_PRIORITY(DMM_THREAD_RX_POLL, DMM_StackPHigh, 200),\n    DMM_GLOBAL_PRIORITY(DMM_THREAD_RX_POLL, DMM_StackPUrgent, 230),\n"),
    ("    DMM_GLOBAL_PRIORITY(DMM_THREAD_RX_IDLE, DMM_StackPNormal, 80),  DMM_GLOBAL_PRIORITY(DMM_THREAD_RX_IDLE, DMM_StackPHigh, 80),\n    DMM_GLOBAL_PRIORITY(DMM_THREAD_RX_IDLE, DMM_StackPUrgent, 150),\n",
     "    DMM_GLOBAL_PRIORITY(DMM_THREAD_RX_IDLE, DMM_StackPNormal, 80),  DMM_GLOBAL_PRIORITY(DMM_THREAD_RX_IDLE, DMM_StackPHigh, 80),\n    DMM_GLOBAL_PRIORITY(DMM_THREAD_RX_IDLE, DMM_StackPUrgent, 175),\n"),
], "DMM priority table: SDK values")

copy(os.path.join(DRIVER, "ot-ti-subg", "radio_subg.c"), "third_party/openthread/platforms/ti/subg-radio/radio_subg.c")
copy(os.path.join(DRIVER, "openthread-core-subg-config.h"), f"{INC}/openthread-core-subg-config.h")
copy(os.path.join(HERE, "openthread-core-subg-matter-wrapper.h"), f"{INC}/openthread-core-subg-matter-wrapper.h")
for stem in BOARDS.values():
    new = p(f"{SYS}/{stem}_subg.syscfg.new")
    subprocess.run([sys.executable, "-I", os.path.join(HERE, "make-subg-syscfg.py"), p(f"{SYS}/{stem}.syscfg"), new], check=True)
    copy(new, f"{SYS}/{stem}_subg.syscfg")
    os.remove(new)
git_patch(os.path.join(HERE, "0003-subg-radio.patch"))
copy(os.path.join(HERE, "subg_platform.gni"), f"{SUBG}/subg_platform.gni")
print(f"S1G radio, headers and SysConfig files ({', '.join(BOARDS)}): in place")

# ---- Thread joining, and the app's two hooks ----
for f in ("subg_provision.h", "subg_provision.cpp", "subg_provision.gni"):
    copy(os.path.join(HERE, f), f"{SUBG}/{f}")

edit(f"{APP}/BUILD.gn", "subg_provision", [
    ('import("${ti_simplelink_sdk_build_root}/ti_simplelink_sdk.gni")\n',
     'import("${ti_simplelink_sdk_build_root}/ti_simplelink_sdk.gni")\n\n'
     '# S1G radio and Thread joining\n'
     'import("${chip_root}/examples/platform/ti/subg/subg_provision.gni")\n'
     'import("${chip_root}/examples/platform/ti/subg/subg_platform.gni")\n'),
    ('ti_sysconfig("sysconfig") {\n  if (ti_simplelink_board == "LP_EM_CC2674P10") {\n',
     'ti_sysconfig("sysconfig") {\n  if (subg_radio) {\n    sources = [ subg_syscfg ]\n'
     '  } else if (ti_simplelink_board == "LP_EM_CC2674P10") {\n'),
    ('    "${project_dir}/src/main.cpp",\n  ]\n',
     '    "${project_dir}/src/main.cpp",\n  ]\n  sources += subg_provision_sources\n'),
    ('  defines = []\n', '  defines = subg_provision_defines\n'),
    ('    "${chip_root}/examples/providers/",\n  ]\n',
     '    "${chip_root}/examples/providers/",\n  ]\n  include_dirs += subg_provision_include_dirs\n'),
], f"{APP} BUILD.gn: S1G SysConfig file, Thread joining")

edit(f"{APP}/src/AppTask.cpp", "SubgProvisionThread", [
    ("#include <ti/drivers/apps/LED.h>\n", "#include <ti/drivers/apps/LED.h>\n\n#include \"subg_provision.h\"\n"),
    ("    bool isThreadEnabled = ThreadStackMgrImpl().IsThreadEnabled();\n",
     "    /* subg: join the Thread network, then open the on-network commissioning window. */\n"
     "    SubgProvisionThread();\n\n"
     "    bool isThreadEnabled = ThreadStackMgrImpl().IsThreadEnabled();\n"),
], f"{APP} AppTask.cpp: SubgProvisionThread()")
