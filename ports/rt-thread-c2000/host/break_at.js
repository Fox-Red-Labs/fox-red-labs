// Debug: from the entry point, run to the Nth hit of a breakpoint and print registers and memory.
//   run.sh break_at.js <bpaddr hex> <nth> [dumpaddr:words,...]
const { join } = require("path");
const a = process.argv.slice(process.argv.findIndex(x => /^[0-9a-f]{4,}$/i.test(x)));
const ds = initScripting();
ds.setScriptingTimeout(10000);
ds.configure(join(__dirname, "../../../c2000-launchpad/tools/F2800137_CL371081.ccxml"));
const s = ds.openSession(/C28xx_CPU1/);
s.target.connect();
s.target.halt();
s.registers.write("PC", 0x80000);
s.breakpoints.add(parseInt(a[0], 16));
const n = parseInt(a[1] || "1", 10);
for (let i = 0; i < n; i++) s.target.run();
if (process.env.STEPS) { for (let i = 0; i < Number(process.env.STEPS); i++) { s.target.stepInto(true); console.log("step pc=0x" + Number(s.registers.read("PC")).toString(16) + " sp=0x" + Number(s.registers.read("SP")).toString(16) + " P=0x" + Number(s.registers.read("P")).toString(16) + " XAR0=0x" + Number(s.registers.read("XAR0")).toString(16) + " XAR7=0x" + Number(s.registers.read("XAR7")).toString(16)); } }
for (const r of ["PC", "SP", "ST0", "ST1", "IER", "IFR", "ACC", "XAR1", "XAR2", "XAR4", "XAR5", "XAR6", "RPC"]) { try { console.log(r + "=0x" + Number(s.registers.read(r)).toString(16)); } catch (e) { console.log(r + " ?"); } }
for (const d of (a[2] || "").split(",").filter(x => x)) {
  const [ad, k] = d.split(":"); const out = [];
  for (let i = 0; i < parseInt(k); i++) out.push(Number(s.memory.readOne(parseInt(ad, 16) + i, 16)).toString(16));
  console.log("mem[" + ad + "]=" + out.join(" "));
}
s.target.disconnect();
ds.shutdown();
