// Mac reference: run the same .wasm files in node's own WebAssembly engine (V8), step by step.
// usage: node ref.js <modules dir> < steps.json > results.json
// A step is {"load": name} or {"fn": name, "args": [..]}; a step with "board_only" is skipped (null).
const fs = require('fs'), path = require('path');
const dir = process.argv[2];
const steps = JSON.parse(fs.readFileSync(0, 'utf8'));
let out = [], inst = null, res = [];
const imports = { env: {
  putc: c => out.push(String.fromCharCode(c)), led: on => out.push('[led ' + on + ']\n'),
  delay_ms: ms => {}, print_i32: v => out.push(v + '\n') } };
for (const s of steps) {
  if (s.board_only) { res.push(null); continue; }
  out = [];
  try {
    if (s.load) {
      const m = new WebAssembly.Module(fs.readFileSync(path.join(dir, s.load + '.wasm')));
      inst = new WebAssembly.Instance(m, imports); res.push({ kind: 'loaded' }); continue;
    }
    const v = inst.exports[s.fn](...s.args);
    res.push({ kind: 'ok', val: v | 0, out: out.join('') });
  } catch (e) { res.push({ kind: 'trap', msg: String(e.message), out: out.join('') }); }
}
process.stdout.write(JSON.stringify(res));
