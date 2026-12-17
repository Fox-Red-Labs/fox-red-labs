// Read the CPSW MAC control and status registers of both MAC ports through the debug port (read only, core left running).
// MAC_CONTROL bit 7 (GIG) and bit 0 (full duplex); MAC_STATUS bits 30 (EXT_GIG) and 29 (EXT_FULLDUPLEX). Offsets: SDK cslr_xge_cpsw.h, 0x2330 + 0x1000 * port index from 0x08020000.
const ds = initScripting(); ds.setScriptingTimeout(60000);
const { nonDebugCores } = ds.configure(require(require("path").join(__dirname, "..", "..", "..", "am243x", "tools", "conn.js"))());
const d = ds.openSession(nonDebugCores.find(c => /CS_DAP_0/.test(c)));
d.target.connect();
const rd = a => Number(d.memory.readOne("0x" + a.toString(16) + "@System_View", 32)) >>> 0;
for (const [name, i] of [["mac_port1", 0], ["mac_port2", 1]]) {
  const c = rd(0x08020000 + 0x2330 + i * 0x1000), s = rd(0x08020000 + 0x2334 + i * 0x1000);
  console.log("FRL_MAC", name, "control=0x" + c.toString(16), "status=0x" + s.toString(16), "gig=" + ((c >> 7) & 1), "fullduplex=" + (c & 1), "ext_gig=" + ((s >> 30) & 1));
}
d.target.disconnect(); ds.shutdown();
