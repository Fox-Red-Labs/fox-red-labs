// Write a 256 kB main-flash image to the F2800137, verify it, read it back, reset and run.
//   run.sh flash.js <image .bin> <readback .bin>      Probe: FRL_PROBE=<probe serial>, or FRL_CCXML=<your .ccxml>.
// Same calls as the sequence that wrote the logged runs (erase and program main flash from word 0x80000,
// verifyBinaryProgram, saveBinary, System Reset); no OTP or security operation. The connection file is made as host/reset.js makes it.
const { join } = require("path");
const fs = require("fs"), os = require("os");
const a = process.argv.slice(process.argv.findIndex(x => x.endsWith(".bin")));
const img = a[0], back = a[1];
let ccxml = process.env.FRL_CCXML;
if (!ccxml) {
  if (!process.env.FRL_PROBE) { console.log("set FRL_PROBE=<probe serial> or FRL_CCXML=<connection file>"); process.exit(2); }
  ccxml = join(os.tmpdir(), "frl-f2800137-" + process.env.FRL_PROBE + ".ccxml");
  fs.writeFileSync(ccxml, fs.readFileSync(join(__dirname, "../../../tools/frl/ccxml/c28x_xds110.ccxml"), "utf8").replace(/\{SERIAL\}/g, process.env.FRL_PROBE));
}
const ds = initScripting();
ds.setScriptingTimeout(600000);
ds.configure(ccxml);
const s = ds.openSession(/C28xx_CPU1/);
s.target.connect();
s.target.reset("System Reset");
const t0 = Date.now();
s.memory.loadBinaryProgram(img, 0x80000);
console.log(`programmed in ${(Date.now() - t0) / 1000} s`);
s.memory.verifyBinaryProgram(img, 0x80000);
console.log("verifyBinaryProgram: ok");
s.memory.saveBinary(0x80000, 0x20000, back);
console.log(`read back to ${back}`);
s.target.reset("System Reset");
s.target.run(false);
s.target.disconnect();
ds.shutdown();
