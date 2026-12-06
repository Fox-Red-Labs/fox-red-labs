var a = 7, b = 3;
print(a + b, a - b, a * b, a % b, Math.floor(a / b), a / b > 2.33);
print(a & b, a | b, a ^ b, a << 2, -a >> 1, -a >>> 28);
print("fox" + "red", "abc".length, "abc".toUpperCase(), "a,b,c".split(",").join("-"));
var s = 0; for (var i = 1; i <= 100; i++) s += i; print("sum", s);
var n = 0; while (n < 5) n++; do { n += 10; } while (n < 30); print("n", n);
function kind(x) { switch (typeof x) { case "number": return "num"; case "string": return "str"; default: return "other"; } }
print(kind(1), kind("x"), kind(null), kind(undefined), kind({}));
print([3, 1, 2].sort().join(""), [1, 2, 3].map(function (x) { return x * x; }).join(","), [1, 2, 3, 4].filter(function (x) { return x % 2 == 0; }).length);
print(parseInt("42px"), parseFloat("3.5e2"), (255).toString(16), (0.5).toFixed(2), Number("0x10"), isNaN("abc"));
print(1 / 3, 0.1 + 0.2, 1e21, 2 ** 10, 5 / 0, -5 / 0);
print("x".charCodeAt(0), String.fromCharCode(72, 105), "  trim  ".trim() + "|", "abcdef".slice(-3), "abcdef".indexOf("cd"));
var o = { x: 1, y: [1, 2], z: { w: "q" } }; print(Object.keys(o).join(), o.z.w, "y" in o, delete o.x, Object.keys(o).length);
