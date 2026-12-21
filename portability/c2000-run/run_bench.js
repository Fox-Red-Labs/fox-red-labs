// Written 2026-12-20. RUN that day on the LAUNCHXL-F2800137 (FFT RAM image and control-loop flash image, three loads each). Adapted from the lab's c2000-launchpad/tools/c2krun.js (bench mode),
// which gave the stored F2800137 reports.
//
// Load a program into the LAUNCHXL-F2800137 over its onboard XDS110, run it to the breakpoint on its `bench_done` function, print
// the variables you name, and disconnect. One debug session.
//   <CCStudio>/ccs/scripting/run.sh run_bench.js <ccxml> <image.out> <comma-separated variables> [stack-map]
//
// WHAT IT DOES TO THE BOARD
//   - It resets the chip and loads <image.out> through CCStudio's loader.
//   - A RAM image (code linked to RAM, the fft `ram` build) is written to RAM only. Flash is not touched. It is gone at the next reset.
//   - A flash image (the control-loop build, the fft `flash` build) ERASES the main-flash sectors it covers and WRITES the image there.
//     The board's own program in those sectors is gone. This script does not back up or restore anything: back up first and restore
//     afterwards with `python3 tools/frl/frl.py backup|restore --board f2800137 --probe <serial>`.
//   - It leaves the chip halted at bench_done with the debug session closed; reset or power-cycle the board to boot from flash.
// It does not call any OTP, security (DCSM) or boot-mode operation.
//
// Output: host_ms=<ms the run took>, stack_used_words=<n> of <size> (when the map is given and has a .stack line), then one
// `name=value` line per variable (unsigned 32-bit for integers; floats print as the debugger shows them). GEL start-up lines from the
// debugger may come before them: the Python side (c28run.py) keeps only the lines above.
const a = process.argv.slice(process.argv.findIndex(x => x.endsWith("run_bench.js")) + 1);
const [ccxml, prog, varlist = "", mapfile = ""] = a;
const ds = initScripting();
ds.setScriptingTimeout(Number(process.env.C2K_TIMEOUT_MS || 120000));
ds.configure(ccxml);
const s = ds.openSession(/C28xx_CPU1/);
s.target.connect();
s.target.reset();
s.memory.loadProgram(prog);
let stk = null;
try {   // paint the .stack section with 0xA5A5 so its use can be read afterwards (the C28x stack grows up)
  const map = require("fs").readFileSync(mapfile, "utf8");
  const m = map.match(/^\.stack\s+\d+\s+([0-9a-f]{8})\s+([0-9a-f]{8})/m);
  if (m) { stk = [parseInt(m[1], 16), parseInt(m[2], 16)]; s.memory.fill(stk[0], stk[1], 0xA5A5, 16); }
} catch (e) { stk = null; }
s.breakpoints.add("bench_done");
const t0 = Date.now();
s.target.run();
console.log(`host_ms=${Date.now() - t0}`);
if (stk) {
  const w = s.memory.read(stk[0], stk[1], 16).map(Number);
  let top = w.length; while (top > 0 && w[top - 1] === 0xA5A5) top--;
  console.log(`stack_used_words=${top} of ${stk[1]}`);
}
for (const name of varlist.split(",").filter(Boolean)) console.log(`${name}=${s.expressions.evaluate(name)}`);
s.target.disconnect();
ds.shutdown();
