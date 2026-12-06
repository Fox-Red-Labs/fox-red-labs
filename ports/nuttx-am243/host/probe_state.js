// Read-only look at timer, UART and clock-select registers after the core is halted: which modules the earlier firmware left powered.
// Run: FRL_CCXML=<your LP-AM243 .ccxml> <CCStudio folder>/ccs/scripting/run.sh ports/nuttx-am243/host/probe_state.js
const { join } = require("path");
const ds = initScripting();
ds.setScriptingTimeout(60000);
if (!process.env.FRL_CCXML) { console.log("set FRL_CCXML=<your LP-AM243 .ccxml> (CCStudio: File > New > Target Configuration File)"); process.exit(2); }
const { cores } = ds.configure(process.env.FRL_CCXML);
const s = ds.openSession(cores.find(c => /Cortex_R5_0_0/.test(c)));
s.target.connect(); s.target.halt();
const regs = {TIMER0_TIDR:0x2400000, TIMER0_TCLR:0x2400038, TIMER8_TIDR:0x2480000, TIMER8_TCLR:0x2480038, TIMER8_TCRR:0x248003c, TIMER9_TIDR:0x2490000, TIMER9_TCLR:0x2490038, TIMER9_TCRR:0x249003c,
  TIMER9_CLKSEL:0x430081D4, TIMER0_CLKSEL:0x43008100, UART0_LCR:0x280000c, UART0_MDR1:0x2800020, VIM_ACTIRQ:0x2fff0020, VIM_PRI0:0x2fff1000};
for (const k of Object.keys(regs)) { let v; try { v = (Number(s.memory.readOne(regs[k], 32)) >>> 0).toString(16); } catch (e) { v = "ERR " + String(e).slice(0, 60); } console.log("FRL_REG", k, v); }
ds.shutdown();
