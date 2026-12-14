// Pulse the hardware reset of the LP-AM243's second Ethernet PHY (address 15, MAC port 2) through the debug port, core state untouched.
// GPIO_RGMII2_PHY_RSTn is GPIO0_20 on pad PRG1_PRU1_GPO18 (SPRUJ12F GPIO table; not among the E3 changes in its table A-2), active low.
// A debugger system reset does not reset the PHYs: their registers keep what the last program wrote. This puts PHY 15 back to its
// power-on (strap) values, as a power cycle would. FRL_PROBE=<probe serial> <CCStudio>/ccs/scripting/run.sh am243x/tools/phy2_reset.js
const ds = initScripting(); ds.setScriptingTimeout(240000);
const { nonDebugCores } = ds.configure(require(require("path").join(__dirname, "conn.js"))());
const d = ds.openSession(nonDebugCores.find(c => /CS_DAP_0/.test(c))); d.target.connect();
const rd = a => Number(d.memory.readOne("0x" + a.toString(16) + "@System_View", 32)) >>> 0;
const wr = (a, v) => d.memory.write("0x" + a.toString(16) + "@System_View", [v >>> 0], 32);
const G = 0x600000, BIT = 1 << 20, PAD = 0xF4150;
const pad0 = rd(PAD), dir0 = rd(G + 0x10);
wr(0xF1008, 0x68EF3490); wr(0xF100C, 0xD172BC5A);       // pad configuration partition 1 unlock (no effect if already open)
wr(G + 0x18, BIT);                                       // SET_DATA01: output latch high first, so no glitch
wr(PAD, 7 | (1 << 18) | (1 << 17));                      // mode 7 (GPIO0_20), receiver on, pull-up, output enabled
wr(G + 0x10, dir0 & ~BIT);                               // DIR01: output
wr(G + 0x1C, BIT);                                       // CLR_DATA01: reset asserted
const tLow = Date.now(); while (Date.now() - tLow < 50) {}   // at least 50 ms low (DP83869 needs microseconds)
const inLow = (rd(G + 0x20) >>> 20) & 1;
wr(G + 0x18, BIT);                                       // reset released
wr(G + 0x10, dir0); wr(PAD, pad0);                       // direction and pad as they were
console.log("FRL_PHY2RESET pad 0x" + pad0.toString(16) + " dir 0x" + dir0.toString(16) + " line read while low " + inLow + " after " + ((rd(G + 0x20) >>> 20) & 1));
ds.shutdown();
