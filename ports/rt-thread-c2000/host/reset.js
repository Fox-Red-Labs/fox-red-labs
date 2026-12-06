// System Reset the F2800137 and let it boot from flash (no load, no flash write).
// Probe: FRL_PROBE=<probe serial> (the XDS110 serial number, as CCStudio lists it), or FRL_CCXML=<your .ccxml>.
const { join } = require("path");
const fs = require("fs"), os = require("os");
let ccxml = process.env.FRL_CCXML;
if (!ccxml) {
  if (!process.env.FRL_PROBE) { console.log("set FRL_PROBE=<probe serial> or FRL_CCXML=<connection file>"); process.exit(2); }
  ccxml = join(os.tmpdir(), "frl-f2800137-" + process.env.FRL_PROBE + ".ccxml");
  fs.writeFileSync(ccxml, fs.readFileSync(join(__dirname, "../../../tools/frl/ccxml/c28x_xds110.ccxml"), "utf8").replace(/\{SERIAL\}/g, process.env.FRL_PROBE));
}
const ds = initScripting();
ds.setScriptingTimeout(60000);
ds.configure(ccxml);
const s = ds.openSession(/C28xx_CPU1/);
s.target.connect();
s.target.reset("System Reset");
s.target.run(false);
s.target.disconnect();
ds.shutdown();
console.log("reset done");
