#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright (c) 2026, rupolom
"""Write an S1G copy of one of TI's CC1354P10 Matter SysConfig files.

Replaces TI's 2.4 GHz IEEE 802.15.4 radio block (used by ot-ti's radio.c) with the
proprietary-mode block radio_subg.c needs, with the names used in
ot-ti-subg/openthread-subg.syscfg of the driver folder. Everything else stays.

Usage: python3 -I make-subg-syscfg.py IN.syscfg OUT.syscfg
"""
import sys

START = "/* Handling for RF frontend characterization */"
END = "/* Red LED */"

PROP = '''/* S1G PHY for radio_subg.c: IEEE 802.15.4g 2-GFSK, 500 kbps. */
RFCustom.prop8 = ["2gfsk500kbps154g"];
var rfCodeExportConfig = RFCustom.radioConfig2gfsk500kbps154g.codeExportConfig;
RFCustom.radioConfig2gfsk500kbps154g.txPower = "10";
rfCodeExportConfig.cmdList_prop = [
    "cmdPropRadioDivSetupPa",
    "cmdFs",
    "cmdPropTxAdv",
    "cmdPropRxAdv",
    "cmdPropCs",
    "cmdTxTest"
];
rfCodeExportConfig.useConst     = true;
rfCodeExportConfig.useMulti     = true;
rfCodeExportConfig.symGenMethod = "Custom";
rfCodeExportConfig.rfMode                 = "RF_prop";
rfCodeExportConfig.cmdPropRadioDivSetupPa = "RF_cmdPropRadioDivSetup";
rfCodeExportConfig.cmdFs                  = "RF_cmdFs";
rfCodeExportConfig.cmdPropTxAdv           = "RF_cmdPropTxAdv";
rfCodeExportConfig.cmdPropRxAdv           = "RF_cmdPropRxAdv";
rfCodeExportConfig.cmdPropCs              = "RF_cmdPropCs";
rfCodeExportConfig.cmdTxTest              = "RF_cmdTxTest";
rfCodeExportConfig.txPower                = "RF_txPowerTable";
rfCodeExportConfig.txPowerSize            = "RF_TX_POWER_TABLE_SIZE";

'''

src = open(sys.argv[1]).read()
a, b = src.index(START), src.index(END)
if "deviceId" in src[a:b] and "const deviceId" not in src[b:]:
    # TI declares deviceId inside the replaced block; later code may use it.
    PROP += "const deviceId = system.deviceData.deviceId;\n\n"
open(sys.argv[2], "w", newline="\n").write(src[:a] + PROP + src[b:])
