// The page's side of the Lab helper (site/flash/bench/helper.js): silent when no helper runs, code checked before any request.
import test from "node:test";
import assert from "node:assert/strict";
import { helperHello, helperCall, backupLine, HELPER } from "../../site/flash/bench/helper.js";

test("the page talks to this computer only", () => assert.match(HELPER, /^http:\/\/127\.0\.0\.1:\d+$/));

test("no helper, or something else on the port, means no offer", async () => {
  assert.equal(await helperHello(async () => { throw new Error("refused"); }), null);
  assert.equal(await helperHello(async () => ({ json: async () => ({ hello: "world" }) })), null);
  assert.deepEqual(await helperHello(async () => ({ json: async () => ({ helper: "frl", version: 1, ops: ["backup"] }) })), ["backup"]);
});

test("a call needs a six-digit code and sends it in the header, never in the address", async () => {
  let asked = 0;
  const f = async (url, o) => { asked++; assert.equal(url, HELPER + "/v1/backup"); assert.equal(o.headers["X-FRL-Pair"], "123456"); assert.deepEqual(JSON.parse(o.body), { board: "cc2340r5" });
    return { json: async () => ({ ok: true, message: "backed up", data: { backup: "/x/cc2340r5-1" } }) }; };
  assert.equal((await helperCall("backup", { board: "cc2340r5" }, "12", f)).ok, false);
  assert.equal(asked, 0);
  const res = await helperCall("backup", { board: "cc2340r5" }, "123456", f);
  assert.equal(res.ok, true); assert.match(backupLine(res), /\/x\/cc2340r5-1/);
});

test("a refusal shows frl's own words and next step", async () => {
  const res = await helperCall("backup", { board: "x" }, "123456", async () => ({ json: async () => ({ ok: false, message: "two probes are connected", next: "unplug one" }) }));
  assert.equal(backupLine(res), "two probes are connected Next: unplug one");
  assert.match((await helperCall("backup", {}, "123456", async () => { throw new Error("gone"); })).message, /did not answer/);
});
