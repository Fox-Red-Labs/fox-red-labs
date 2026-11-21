// bootAndHold (cc-saci.js): before the page saves a CC23xx board's flash it starts the board's program and stops it
// before it can sleep. On the LP-EM-CC2340R5 (2026-11-12) a program that sleeps closed the memory port and every demo
// stopped with "the chip did not answer the debugger". The fake chip here sleeps a set time after it starts.
import test from "node:test";
import assert from "node:assert/strict";
import { Saci, FAMILY } from "../../site/flash/cc-saci.js";

function chip(sleepsAfterMs) {
  const c = { quiet: 0, tries: [], halted: false };
  const sc = new Saci({
    select: -1, csw: -1,
    async write32(a, v) { if (c.asleep) throw new Error("ack 7"); if (a === 0xE000EDF0 && (v & 2)) c.halted = true; },
    async read32(a) { if (c.asleep) throw new Error("ack 7"); return a === 0xE000EDF0 && c.halted ? 1 << 17 : 0; },
  }, () => {}, FAMILY.cc23);
  sc.enter = async () => { c.inSaci = true; c.asleep = false; };
  sc.status = async () => { if (c.asleep) throw new Error("ack 7"); return c.inSaci ? { boot: 0x20, ahbOpen: false } : { boot: 0x37, ahbOpen: true }; };
  sc.bootQuiet = async (ms) => { c.tries.push(ms); c.inSaci = false; c.asleep = ms >= sleepsAfterMs; return sc.status(); };
  c.inSaci = true;
  return { c, sc };
}

test("a program that sleeps after 100 ms is stopped on the first, short wait", async () => {
  const { c, sc } = chip(100);
  const st = await sc.bootAndHold();
  assert.equal(st.held, true);
  assert.equal(c.halted, true);
  assert.deepEqual(c.tries, [40]);
});

test("a program that is asleep before any wait ends is reported as not held, never as read", async () => {
  const { c, sc } = chip(10);
  const st = await sc.bootAndHold();
  assert.notEqual(st.held, true);
  assert.equal(st.ahbOpen, false);
  assert.equal(c.halted, false);
  assert.ok(c.tries.length > 1);
});
