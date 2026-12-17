// Load the flash kernel into RAM through the debug probe and start it. The chip then listens on SCI-A for the host (host/fkhost.py).
//   run.sh kernel_load.js <flash_kernel.out>      Probe: FRL_PROBE=<probe serial>
// Steps: System Reset, load the .out into RAM, clear 0x0002..0x0081 (the kernel's one initialised variable, erasedAlready, lives there and
// is only set by the C start-up code the kernel skips: its entry point calls main directly), set the PC to the entry point, run, disconnect.
const a = process.argv.slice(process.argv.findIndex(x => x.endsWith(".out")));
const ccxml = require(require("path").join(__dirname, "ccxml.js"))();
const ds = initScripting();
ds.setScriptingTimeout(120000);
ds.configure(ccxml);
const s = ds.openSession(/C28xx_CPU1/);
s.target.connect();
s.target.reset("System Reset");
s.memory.loadProgram(a[0]);
s.memory.fill(0x2, 0x80, 0, 16);
console.log("erasedAlready first words after fill: " + s.memory.read(0x2, 4, 16).map(Number).join(","));
console.log("kernel loaded, pc=0x" + Number(s.registers.read("PC")).toString(16));
s.target.run(false);
const t0 = Date.now(); while (Date.now() - t0 < 400) {}
console.log("halted after 400 ms: " + s.target.isHalted());
s.target.disconnect();
ds.shutdown();
console.log("kernel running");
