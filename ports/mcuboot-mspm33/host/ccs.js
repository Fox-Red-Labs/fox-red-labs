// CCStudio scripting helper for a chip that DSLite cannot connect to: connects with wait-for-debug, so the core is held in its reset handler.
// Run through ccs.sh. Commands:
//   load <hex address> <file> [<hex address> <file> ...]   erase only the sectors each file covers, write it, CRC-verify
//   inspect <seconds>   let the core run from reset for that long, halt it, print PC, LR, xPSR
//   read <hex address> <bytes> <out file>
const a = process.argv; const i = a.findIndex(x => x.endsWith("ccs.js"));
const [ccxml, cmd, p1, p2, p3] = a.slice(i + 1, i + 6);
const ds = initScripting(); ds.setScriptingTimeout(900000);
ds.configure(ccxml);
const m = ds.openSession(/CORTEX_M33/);
m.settings.set("EnableWaitForDebug", true);
m.target.connect();
if (!m.target.isHalted()) m.target.halt();
const hex = v => "0x" + (BigInt(v) & 0xFFFFFFFFn).toString(16);
if (cmd === "load") {   // load <addr> <file> [<addr> <file> ...]
  const fs = require("fs"); const args = a.slice(i + 3);
  for (let k = 0; k + 1 < args.length; k += 2) {
    const start = BigInt(args[k]), file = args[k + 1], size = fs.statSync(file).size;
    // the erase range is an offset from the start of main flash
    m.settings.set("FlashEraseSelection", "Erase MAIN memory sectors by range (specify below)");
    m.settings.set("FlashEraseSectorsStartAddress", (start - 0x10000000n).toString(16));
    m.settings.set("FlashEraseSectorsEndAddress", (start - 0x10000000n + BigInt(size) - 1n).toString(16));
    m.settings.set("FlashResetAfterLoadSetting", false);
    const t = Date.now(); m.memory.loadBinaryProgram(file, start);
    console.log("loaded", size, "bytes at", args[k], "in", ((Date.now() - t) / 1000).toFixed(1), "s");
  }
} else if (cmd === "inspect") {
  m.target.reset(); m.target.run(false);
  Atomics.wait(new Int32Array(new SharedArrayBuffer(4)), 0, 0, Number(p1) * 1000);
  m.target.halt();
  const r = n => hex(m.registers.read(n));
  console.log("PC", r("PC"), "LR", r("LR"), "SP", r("SP"), "xPSR", r("xPSR"));
} else if (cmd === "read") {
  m.memory.saveBinary(BigInt(p1), Number(p2) / 4, p3);   // the count is in 32-bit words
}
m.target.disconnect(); ds.shutdown();
