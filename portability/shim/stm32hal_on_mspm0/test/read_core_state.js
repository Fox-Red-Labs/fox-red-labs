// Wait-for-debug connect to the LP-MSPM33C321A, halt, print the core registers and the fault status registers, disconnect. Writes nothing.
//   ccs/scripting/run.sh read_core_state.js <ccxml>
const a = process.argv; const i = a.findIndex(x => x.endsWith("read_core_state.js"));
const ccxml = a[i + 1];
const ds = initScripting(); ds.setScriptingTimeout(300000);
ds.configure(ccxml);
const m = ds.openSession(/CORTEX_M33/);
m.settings.set("EnableWaitForDebug", true);
m.target.connect();
if (!m.target.isHalted()) m.target.halt();
const h = (n) => "0x" + (BigInt(n) & 0xFFFFFFFFn).toString(16).padStart(8, "0");
for (const r of ["PC", "SP", "LR", "xPSR", "R0", "R1", "R2", "R3"]) { try { console.log(r, h(m.registers.read(r))); } catch (e) { console.log(r, "n/a"); } }
for (const [n, ad] of [["CFSR", 0xE000ED28], ["HFSR", 0xE000ED2C], ["MMFAR", 0xE000ED34], ["BFAR", 0xE000ED38], ["SHCSR", 0xE000ED24], ["VTOR", 0xE000ED08], ["CONTROL?", 0xE000ED88]]) {
  try { console.log(n, h(m.memory.readWord(0, ad))); } catch (e) { console.log(n, "n/a"); }
}
m.target.disconnect(); ds.shutdown();
