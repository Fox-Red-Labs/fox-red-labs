// The radio demos' serial verdicts (site/flash/bench/serial-check.js): a counting message, a line that must appear, a binary log.
import test from "node:test";
import assert from "node:assert/strict";
import { messageCheck, serialEnough, serialVerdict } from "../../site/flash/bench/serial-check.js";

const msg = { kind: "uart", message: "Hello from my LaunchPad", baud: 115200, seconds: 15 };
const btn = { kind: "uart", message: "buttons: BTN-1", contains: true };
const log = { kind: "uart", message: "", contains: true, binary: true, minBytes: 64 };

test("a counting message needs two lines with two counts", () => {
  assert.equal(messageCheck("> Hello from my LaunchPad 1\r\n", msg.message).ok, false);
  assert.equal(messageCheck("> Hello from my LaunchPad 1\r\n> Hello from my LaunchPad 1\r\n", msg.message).ok, false);
  const v = serialVerdict(msg, "> Hello from my LaunchPad 1\r\n> Hello from my LaunchPad 2\r\n", 60, "Print");
  assert.equal(v.ok, true); assert.match(v.head, /^It works/); assert.match(v.detail, /LaunchPad 2/);
});

test("a line that must appear: found, missing, and silence each say so", () => {
  assert.equal(serialVerdict(btn, "boot\nbuttons: BTN-1 up BTN-2 up\n", 40, "Buttons").ok, true);
  assert.equal(serialVerdict(btn, "\u001b[0;36m[D][old:260]: tail of the last program buttons: BTN-1 up, BTN-2 up\n", 90, "Buttons").detail, "Read from the board: buttons: BTN-1 up, BTN-2 up");
  const miss = serialVerdict(btn, "something else\n", 15, "Buttons");
  assert.equal(miss.ok, false); assert.match(miss.detail, /something else/);
  assert.equal(serialVerdict(btn, "", 0, "Buttons").detail, "Nothing arrived.");
});

test("a binary log is judged by bytes, not text", () => {
  assert.equal(serialVerdict(log, "��", 63, "Zigbee").ok, false);
  const v = serialVerdict(log, "��", 640, "Zigbee");
  assert.equal(v.ok, true); assert.match(v.detail, /640 bytes/);
  assert.match(serialVerdict(log, "", 0, "Zigbee").head, /sent nothing/);
});

test("the read stops as soon as the check is settled", () => {
  assert.equal(serialEnough(log, "", 64), true); assert.equal(serialEnough(log, "", 10), false);
  assert.equal(serialEnough(btn, "buttons: BTN-1 up", 17), true);
  assert.equal(serialEnough(msg, "> Hello from my LaunchPad 1\n", 28), false);
});
