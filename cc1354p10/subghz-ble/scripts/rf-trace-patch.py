#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-3-Clause
# Copyright (c) 2026, rupolom
"""Make a traced copy of TI's RF driver source for the base case (test builds only).

  python3 rf-trace-patch.py <TI RFCC26X2_multiMode.c> <output .c> [--plain] [fix ...]

The copy counts the steps of a client change (the driver calls it a PHY change) and adds
subg_rf_snapshot(), which the console command `subgble trace` prints. TI's tree is not
touched. Every edit is placed by a line that must occur exactly once; the script stops
if the source differs from the one it was written for.

Optional fixes (named on the command line) are listed in FIXES below. With --plain the
copy carries only the named fixes: no counters, no snapshot function.
"""
import sys

src, dst, fixes = sys.argv[1], sys.argv[2], sys.argv[3:]
TRACE = "--plain" not in fixes
fixes = [f for f in fixes if f != "--plain"]
text = open(src, encoding="utf-8", errors="replace").read()


def once(needle):
    n = text.count(needle)
    if n != 1:
        sys.exit(f"text occurs {n} times, expected 1: {needle!r}")


def after(needle, add):
    global text
    once(needle)
    text = text.replace(needle, needle + add)


def before(needle, add):
    global text
    once(needle)
    text = text.replace(needle, add + needle)


def swap(needle, new):
    global text
    once(needle)
    text = text.replace(needle, new)


def add_trace():
    global text
    # Counters. [0] client change asked, [1] started, [2] interrupts while changing,
    # [3] their flags OR-ed, [4] change finished, [5] interrupts in the active handler,
    # [6] flags of the last one, [7] power-ups. [8] is set only by the synthesizer-off
    # variant (status of its command); nothing else counts it.
    after("static RF_RatModule             RF_ratModule;\n",
          "\n/* Trace (test build). */\nvolatile uint32_t subg_rf_dbg[12];\n")

    before("SwiP_or(&RF_swiFsmObj, RF_FsmEventInitChangePhy);", "subg_rf_dbg[0]++; ")
    after("RF_core.status = RF_CoreStatusPhySwitching;", " subg_rf_dbg[1]++;")
    swap("    uint32_t rfcpeifg = RFCCpeIntGetAndClear(RF_CPE0_INT_MASK);\n\n    if (rfcpeifg & IRQ_LAST_COMMAND_DONE)",
         "    uint32_t rfcpeifg = RFCCpeIntGetAndClear(RF_CPE0_INT_MASK);\n"
         "    subg_rf_dbg[2]++; subg_rf_dbg[3] |= rfcpeifg;\n\n    if (rfcpeifg & IRQ_LAST_COMMAND_DONE)")
    before("e &= ~RF_FsmEventFinishChangePhy;", "subg_rf_dbg[4]++; ")
    after("    uint32_t          nextEvent    = 0;\n\n    /* Handle PA switching. */\n",
          "    subg_rf_dbg[5]++; subg_rf_dbg[6] = HWREG(RFC_DBELL_BASE + RFC_DBELL_O_RFCPEIFG);\n")
    after("        /* RF core boot process is now finished */\n", "        subg_rf_dbg[7]++;\n")

    text += r'''

/* ---- Trace (test build): state of the driver for `subgble trace` ---- */
static uint32_t subgRfCmdWord(RF_Cmd *volatile c)
{
    if (c == NULL)
    {
        return 0xFFFFFFFFu;
    }
    return ((uint32_t)c->pOp->commandNo << 16) | c->pOp->status;
}

void subg_rf_snapshot(uint32_t out[28])
{
    uintptr_t key = HwiP_disable();
    RF_Cmd   *pend = (RF_Cmd *)List_head(&RF_cmdQ.pPend);
    RF_Cmd   *done = (RF_Cmd *)List_head(&RF_cmdQ.pDone);
    bool      on   = (HWREG(PRCM_BASE + NONSECURE_OFFSET + PRCM_O_PDSTAT0) & PRCM_PDSTAT0_RFC_ON) != 0;

    out[0]  = RF_core.status;
    out[1]  = (uint32_t)RF_currClient;
    out[2]  = subgRfCmdWord(RF_cmdQ.pCurrCmdBg);
    out[3]  = subgRfCmdWord(RF_cmdQ.pCurrCmdFg);
    out[4]  = subgRfCmdWord(pend);
    out[5]  = subgRfCmdWord(done);
    out[6]  = RF_powerConstraint;
    out[7]  = on ? HWREG(RFC_DBELL_BASE + RFC_DBELL_O_RFCPEIFG) : 0;
    out[8]  = on ? HWREG(RFC_DBELL_BASE + RFC_DBELL_O_RFCPEIEN) : 0;
    out[9]  = (on && (HWREG(RFC_PWR_BASE + RFC_PWR_O_PWMCLKEN) & RFC_PWR_PWMCLKEN_RAT_M)) ? HWREG(RFC_RAT_BASE + RFC_RAT_O_RATCNT) : 0;
    out[10] = RF_cmdQ.pCurrCmdBg ? (uint32_t)RF_cmdQ.pCurrCmdBg->pClient : 0;
    out[11] = pend ? (uint32_t)pend->pClient : 0;
    for (int i = 0; i < 8; i++)
    {
        out[12 + i] = subg_rf_dbg[i];
    }
    /* The running command's chain: ops 2 to 5, then op 2's start time and trigger/condition,
       then op 1's. */
    for (int i = 20; i < 28; i++)
    {
        out[i] = 0;
    }
    if (RF_cmdQ.pCurrCmdBg)
    {
        RF_Op *op = RF_cmdQ.pCurrCmdBg->pOp;
        out[26]   = op->startTime;
        out[27]   = ((uint32_t)(*(uint8_t *)&op->startTrigger) << 8) | *(uint8_t *)&op->condition;
        for (int i = 0; i < 4 && op->pNextOp; i++)
        {
            op          = op->pNextOp;
            out[20 + i] = ((uint32_t)op->commandNo << 16) | op->status;
            if (i == 0)
            {
                out[24] = op->startTime;
                out[25] = ((uint32_t)(*(uint8_t *)&op->startTrigger) << 8) | *(uint8_t *)&op->condition;
            }
        }
    }
    HwiP_restore(key);
}
'''



if TRACE:
    add_trace()

# ---- optional fixes -------------------------------------------------------------
FIXES = {}


def fix(name):
    def reg(fn):
        FIXES[name] = fn
        return fn
    return reg


@fix("fsoff")
def fix_fsoff():
    """Switch the synthesizer off before the new client's set-up command.

    On a client change the driver sends the new set-up command to a running radio core.
    If the old client left the synthesizer on (a receive, or a stand-alone CMD_FS), the
    set-up runs with the synthesizer still powered on the old band. This puts CMD_FS_OFF
    in front of the chain. Its result is kept in subg_rf_dbg[8].
    """
    after("static RF_RatModule             RF_ratModule;\n",
          "\n/* Fix under test: CMD_FS_OFF sent ahead of the set-up on a client change. */\n"
          "static rfc_CMD_FS_OFF_t subgRfFsOff;\n")
    swap("            /* Send the command chain */\n"
         "            RF_dbellSubmitCmdAsync((uint32_t)pRadioSetup);\n\n"
         "            /* Invoke the global callback. */\n",
         "            /* Fix under test: synthesizer off first, then the set-up chain. */\n"
         + ("            subg_rf_dbg[8]                        = subgRfFsOff.status;\n" if TRACE else "") +
         "            subgRfFsOff.commandNo                = CMD_FS_OFF;\n"
         "            subgRfFsOff.status                   = IDLE;\n"
         "            subgRfFsOff.pNextOp                  = (RF_Op*)pRadioSetup;\n"
         "            subgRfFsOff.startTime                = 0;\n"
         "            subgRfFsOff.startTrigger.triggerType = TRIG_NOW;\n"
         "            subgRfFsOff.condition.rule           = COND_ALWAYS;\n"
         "            RF_dbellSubmitCmdAsync((uint32_t)&subgRfFsOff);\n\n"
         "            /* Invoke the global callback. */\n")


@fix("pwrcycle")
def fix_pwrcycle():
    """Power the radio core down on a client change instead of reconfiguring it in place.

    The next client then starts from a power-up, as it does after the radio was idle.
    Same steps as the driver's own power-down event, taken once the driver has decided
    the change may go ahead. If a radio timer callback is still to be served the driver's
    in-place change runs as before.
    """
    before("            /* Indicate that we are changing phy on the RF core. */\n",
           "            /* Workaround, not a TI change: with two clients on different PHYs (BLE and\n"
           "               802.15.4g here), the in-place PHY change below leaves the next client's\n"
           "               first command chain without its last-command-done interrupt. Power the\n"
           "               core down instead, so every client starts from a power-up, as it does\n"
           "               when it is the only client. Skipped while a RAT interrupt is pending. */\n"
           "            if (RF_ratModule.pendingInt == 0U)\n"
           "            {\n"
           "                /* Not RF_ratReleaseChannels(): it refuses while a command is pending,\n"
           "                   and one always is here. */\n"
           "                RF_ratSuspendChannels();\n"
           "                RF_core.status = RF_CoreStatusPoweringDown;\n"
           "                ClockP_stop(&RF_clkInactivityObj);\n"
           "                HwiP_restore(key);\n"
           "                RF_corePowerDown();\n"
           "                RF_invokeGlobalCallback(RF_GlobalEventRadioPowerDown, NULL);\n"
           "                Power_releaseConstraint(PowerCC26XX_DISALLOW_STANDBY);\n"
           "                Power_releaseDependency(PowerCC26XX_DOMAIN_RFCORE);\n"
           "                if (RFCC26XX_hwAttrs.xoscHfAlwaysNeeded == false)\n"
           "                {\n"
           "                    Power_releaseDependency(PowerCC26XX_XOSC_HF);\n"
           "                }\n"
           "                if (RF_core.manualXoscHfSelect)\n"
           "                {\n"
           "                    RF_core.manualXoscHfSelect = false;\n"
           "                    Power_releaseConstraint(PowerCC26XX_SWITCH_XOSC_HF_MANUALLY);\n"
           "                }\n"
           "                RF_core.fxn    = RF_fsmPowerUpState;\n"
           "                RF_core.status = RF_CoreStatusIdle;\n"
           + ("                subg_rf_dbg[2]++;\n" if TRACE else "") +
           "                RF_dispatchNextEvent();\n"
           "                e &= ~RF_FsmEventInitChangePhy;\n"
           "                if (e)\n"
           "                {\n"
           "                    SwiP_or(&RF_swiFsmObj, e);\n"
           "                }\n"
           "                return;\n"
           "            }\n")


for f in fixes:
    if f not in FIXES:
        sys.exit(f"unknown fix {f!r}; known: {sorted(FIXES)}")
    FIXES[f]()

open(dst, "w", encoding="utf-8").write(text)
print(f"wrote {dst} ({len(text.splitlines())} lines), trace: {TRACE}, fixes: {fixes or 'none'}")
