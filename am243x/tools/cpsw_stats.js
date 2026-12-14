// Read the CPSW host port, MAC port 1 and MAC port 2 frame counters through the debug port's system view, core left running.
// /Applications/ti/ccs2101/ccs/scripting/run.sh am243x/tools/cpsw_stats.js  (core left running). Reads the three statistics blocks. Labels from the SDK's CSL header (networking/enet/hw_include/xge/V4/cslr_xge_cpsw.h,
// CSL_Xge_cpswRegs at CPSW_NU = 0x08020000): P0_STATS at +0x1A000 = 0x0803A000 is the host port, PN_STATS[0] at 0x0803A200 is MAC port 1, PN_STATS[1] at 0x0803A400 is MAC port 2.
// On the host port, rx counts frames the host sent into the switch and tx counts frames the switch handed to the host. Offsets 0x28 ALE_Drop, 0x88 Portmask_Drop, 0xA8 ALE_Unkn_Uni.
const { join } = require("path");
const ds = initScripting(); ds.setScriptingTimeout(30000);
const { nonDebugCores } = ds.configure(require(require("path").join(__dirname, "conn.js"))());
const d = ds.openSession(nonDebugCores.find(c => /CS_DAP_0/.test(c)));
d.target.connect();
const rd = a => Number(d.memory.readOne("0x" + a.toString(16) + "@System_View", 32)) >>> 0;
const regs = [[0, "rx_good"], [4, "rx_broadcast"], [8, "rx_multicast"], [0x10, "rx_crc_err"], [0x28, "ale_drop"], [0x30, "rx_octets"], [0x34, "tx_good"], [0x38, "tx_broadcast"], [0x3C, "tx_multicast"], [0x64, "tx_octets"], [0x88, "portmask_drop"], [0xA8, "ale_unknown_unicast"]];
for (const [p, base] of [["host_port0", 0x803A000], ["mac_port1", 0x803A200], ["mac_port2", 0x803A400]]) {
  const o = regs.map(([off, n]) => n + "=" + rd(base + off));
  console.log("FRL_CPSW " + p + "@0x" + base.toString(16) + " " + o.join(" ") + " stat_port_en=0x" + rd(0x8020014).toString(16));
}
ds.shutdown();
