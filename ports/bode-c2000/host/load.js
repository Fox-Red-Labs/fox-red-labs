// Load the loop firmware into RAM through the probe and start it. Nothing is written to flash.
//   run.sh load.js <bode.out>      Probe: FRL_PROBE=<probe serial>
// Steps: System Reset, load the .out into RAM, run, disconnect (the chip keeps running).
const a = process.argv.slice(process.argv.findIndex(x => x.endsWith(".out")));
const ccxml = require(require("path").join(__dirname, "ccxml.js"))();
const ds = initScripting();
ds.setScriptingTimeout(120000);
ds.configure(ccxml);
const s = ds.openSession(/C28xx_CPU1/);
s.target.connect();
s.target.reset("System Reset");
s.memory.loadProgram(a[0]);
console.log("loaded, pc=0x" + Number(s.registers.read("PC")).toString(16));
s.target.run(false);
const t0 = Date.now(); while (Date.now() - t0 < 500) {}
console.log("halted after 500 ms: " + s.target.isHalted());
s.target.disconnect();
ds.shutdown();
console.log("firmware running");
