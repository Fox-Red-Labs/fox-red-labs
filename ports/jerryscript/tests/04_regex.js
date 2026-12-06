print(/fo+x/.test("a foooox b"), /^\d{3}-\d{4}$/.test("555-1234"), /^\d{3}-\d{4}$/.test("5551234"));
var m = "key=value; other=thing".match(/(\w+)=(\w+)/); print(m[0], m[1], m[2], m.index);
print("2026-11-20".replace(/(\d+)-(\d+)-(\d+)/, "$3/$2/$1"));
print("a1b22c333".replace(/\d+/g, function (d) { return "<" + d.length + ">"; }));
print("one  two   three".split(/\s+/).join("|"), "abc".split("").join(","));
var re = /a(b)?/g, r, out = []; while ((r = re.exec("ab a ab")) !== null) out.push(r[0] + ":" + r.index); print(out.join(" "));
print(/(?:x|y)+z/i.test("XYXz"), "AbC".search(/[a-z]+$/), /a.c/s.test("a\nc"), /^b/m.test("a\nb"));
print("The Quick Brown".match(/[A-Z]/g).join(""), "x".match(/y/));
