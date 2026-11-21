// The board description the page hands the flash engine must keep the board's id and family. Without them the engine
// chose the family from the flash word size alone, drove an LP-AM13E230 as an MSPM33, loaded its helper at 0x30000000
// (memory the AM13 does not have), and left the chip half written and not answering (2026-11-12).
import test from "node:test";
import assert from "node:assert/strict";
import vm from "node:vm";
import { readFileSync } from "node:fs";
import { familyOf } from "../../site/flash/families/index.js";

const src = readFileSync(new URL("../../site/flash/bench/bench.js", import.meta.url), "utf8");
const body = src.slice(src.indexOf("function sessionBoard("), src.indexOf("\n}\n", src.indexOf("function sessionBoard(")) + 2);
const sessionBoard = vm.runInNewContext(body + "\nsessionBoard", { n: (s) => parseInt(s, 16) });
const boards = JSON.parse(readFileSync(new URL("../../site/flash/bench/boards.json", import.meta.url), "utf8"));
const list = boards.boards || boards;

test("every writable board reaches the engine with its own family and RAM start", () => {
  const want = { am13e230: ["am13", 0x20000000], mspm33c321a: ["mspm33", 0x30000000] };
  for (const b of list.filter((x) => x.programmable && x.flash && x.gpio)) {
    const s = sessionBoard(b, null);
    assert.equal(s.id, b.id);
    if (want[b.id]) { assert.equal(familyOf(s).id, want[b.id][0], b.id); assert.equal(familyOf(s).ramStart, want[b.id][1], b.id); }
    else assert.equal(familyOf(s).id, "mspm0", b.id);
  }
});

test("the AM13 is offered only with its family reachable", () => {
  const am13 = list.find((x) => x.id === "am13e230");
  if (am13.programmable) assert.equal(familyOf(sessionBoard(am13, null)).id, "am13");
});
