// Recovery when the SBL hangs inside a call to the device manager (the flash helper then never runs):
// System Reset, and stop sbl_ospi at Bootloader_parseAndLoadMultiCoreELF, before it reads the application.
// FRL_BP = that symbol's address in the SBL's .out (tiarmnm). REPO = full path of this repo, FRL_PROBE = probe serial.
const { join } = require("path");
const ds = initScripting();
ds.setScriptingTimeout(60000);
const { cores } = ds.configure(require(join(process.env.REPO, "am243x/tools/conn.js"))());
const s = ds.openSession(cores.find(c => /Cortex_R5_0_0/.test(c)));
s.target.connect();
s.target.reset("System Reset");
try { s.target.halt(); } catch (e) {}
s.breakpoints.add(Number(process.env.FRL_BP));
try { s.target.run(); } catch (e) { console.log("FRL_run:", String(e).slice(0, 200)); }
for (let i = 0; i < 100; i++) {   // run() can return before the core has stopped
  try { s.registers.read("PC"); break; } catch (e) { Atomics.wait(new Int32Array(new SharedArrayBuffer(4)), 0, 0, 100); }
}
console.log("FRL_HALTED pc " + s.registers.read("PC").toString(16));
s.breakpoints.removeAll();
// disconnecting lets the core run on: put a branch-to-self (Thumb) where it stopped, so it waits there
s.memory.write(Number(process.env.FRL_BP), [0xe7fe], 16);
ds.shutdown();
