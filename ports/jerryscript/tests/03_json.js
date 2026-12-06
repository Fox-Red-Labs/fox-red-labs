var o = { name: "board", n: [1, 2.5, -3], ok: true, nil: null, nested: { a: "x\ny" } };
var s = JSON.stringify(o); print(s);
var p = JSON.parse(s); print(p.name, p.n[1], p.ok, p.nil, p.nested.a.length, JSON.stringify(p) === s);
print(JSON.stringify([1, "a", undefined, function () { }]), JSON.stringify({ u: undefined, d: 1 }));
print(JSON.stringify({ a: 1, b: [1, 2] }, null, 2));
print(JSON.parse('{"x":[1,{"y":2}]}').x[1].y, JSON.parse("1e3"), JSON.parse('"\\u0041"'));
try { JSON.parse("{bad"); print("no error"); } catch (e) { print("caught", e.name); }
print(JSON.stringify("quote\"and\\slash"), JSON.stringify(1 / 0), JSON.stringify(new Date(0)));
print(JSON.parse('[1,2,3]', function (k, v) { return typeof v === "number" ? v * 2 : v; }).join());
