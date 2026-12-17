// Read the whole main flash (0x20000 words from 0x80000) through the probe. Read-only. Optionally reset and run afterwards.
//   run.sh flash_readback.js <out .bin> [reset]      Probe: FRL_PROBE=<probe serial>
const a = process.argv.slice(process.argv.findIndex(x => x.endsWith(".bin")) - 0);
const ccxml = require(require("path").join(__dirname, "ccxml.js"))();
const i = process.argv.findIndex(x => x.endsWith("flash_readback.js"));
const out = process.argv[i + 1], reset = process.argv[i + 2] === "reset";
const ds = initScripting();
ds.setScriptingTimeout(120000);
ds.configure(ccxml);
const s = ds.openSession(/C28xx_CPU1/);
s.target.connect();
const t0 = Date.now();
try { s.target.halt(); } catch (e) {}
s.memory.saveBinary(0x80000, 0x20000, out);
console.log(`saved ${out} in ${(Date.now() - t0) / 1000} s`);
if (reset) { s.target.reset("System Reset"); s.target.run(false); console.log("reset and running"); }
s.target.disconnect();
ds.shutdown();
