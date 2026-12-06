function thrower(k) { if (k == 1) throw new Error("boom"); if (k == 2) throw new TypeError("bad type"); if (k == 3) null.x; if (k == 4) undefinedFunction(); if (k == 5) throw "plain string"; return "fine"; }
for (var k = 0; k <= 5; k++) { try { print(k, thrower(k)); } catch (e) { print(k, e instanceof Error ? e.name : typeof e, e instanceof Error ? e.message.length > 0 : e); } finally { print("finally", k); } }
function nested() { try { try { throw new RangeError("inner"); } finally { print("cleanup"); } } catch (e) { return e.name + ":" + e.message; } }
print(nested());
function MyErr(m) { this.message = m; this.name = "MyErr"; } MyErr.prototype = Object.create(Error.prototype);
try { throw new MyErr("custom"); } catch (e) { print(e.name, e.message, e instanceof Error, String(e)); }
function deep(n) { return n == 0 ? 0 : 1 + deep(n - 1); } print(deep(100));
var overflow = false; function runaway(n) { return runaway(n + 1) + 1; } try { runaway(0); } catch (e) { overflow = e instanceof RangeError; } print("stack overflow caught", overflow);
try { eval("var = ;"); } catch (e) { print(e.name); }
try { new Array(-1); } catch (e) { print(e.name); }
print("before uncaught");
throw new Error("end of test");
