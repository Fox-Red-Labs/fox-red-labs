// Halt the F2800137 where it is and print PC, SP and the address of the symbol table entry nearest to PC is looked up on the Mac with nm2000.
// Probe: FRL_PROBE=<probe serial>. No reset, no flash write.
const { join } = require("path");
const fs = require("fs"), os = require("os");
const ccxml = join(os.tmpdir(), "frl-f2800137-" + process.env.FRL_PROBE + ".ccxml");
fs.writeFileSync(ccxml, fs.readFileSync(join(__dirname, "../../../tools/frl/ccxml/c28x_xds110.ccxml"), "utf8").replace(/\{SERIAL\}/g, process.env.FRL_PROBE));
const ds = initScripting();
ds.setScriptingTimeout(60000);
ds.configure(ccxml);
const s = ds.openSession(/C28xx_CPU1/);
s.target.connect();
s.target.halt();
for (const r of ["PC", "SP", "RPC", "ST0", "ST1"]) { try { console.log(r + "=" + s.registers.read(r).toString(16)); } catch (e) { console.log(r + " unreadable"); } }
s.target.run(false);
s.target.disconnect();
ds.shutdown();
