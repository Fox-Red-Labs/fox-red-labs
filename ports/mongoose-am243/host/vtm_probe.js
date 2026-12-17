// Read the first words of the thermal sensor (VTM) blocks through the debug port's system view (CS_DAP_0). Read only.
// FRL_PROBE=<probe serial> <CCStudio>/ccs/scripting/run.sh ports/mongoose-am243/host/vtm_probe.js
const ds = initScripting(); ds.setScriptingTimeout(60000);
const { nonDebugCores } = ds.configure(require(require("path").join(__dirname, "..", "..", "..", "am243x", "tools", "conn.js"))());
const d = ds.openSession(nonDebugCores.find(c => /CS_DAP_0/.test(c)));
d.target.connect();
const rd = a => Number(d.memory.readOne("0x" + a.toString(16) + "@System_View", 32)) >>> 0;
for (const base of [0x00B00000, 0x00B00300, 0x00B01000, 0x00B01300]) {
  const out = [];
  for (let i = 0; i < 12; i++) { try { out.push("0x" + rd(base + 4 * i).toString(16)); } catch (e) { out.push("ERR"); break; } }
  console.log("FRL_VTM", "0x" + base.toString(16), out.join(" "));
}
d.target.disconnect(); ds.shutdown();
