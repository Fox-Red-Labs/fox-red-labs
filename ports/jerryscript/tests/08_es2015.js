class Animal { constructor(n) { this.name = n; } speak() { return this.name + " makes a sound"; } static make(n) { return new this(n); } }
class Dog extends Animal { speak() { return super.speak() + ": woof"; } get shout() { return this.name.toUpperCase(); } }
var d = Dog.make("rex"); print(d.speak(), d.shout, d instanceof Animal);
var [x, , y = 9, ...rest] = [1, 2, undefined, 4, 5]; var { p, q: { r }, z = "dz" } = { p: 1, q: { r: 2 } };
print(x, y, rest.join(), p, r, z);
var tpl = `sum=${1 + 2} str=${"a" + "b"}`; print(tpl, ((a, b = 2, ...c) => a + b + c.length)(1, undefined, 7, 8));
function* gen(n) { for (var i = 0; i < n; i++) yield i * i; } print([...gen(5)].join(), Array.from(gen(3)).length);
var m = new Map([["a", 1], ["b", 2]]); m.set("c", 3); var st = new Set([1, 2, 2, 3, 3, 3]);
print(m.size, m.get("b"), [...m.keys()].join(), st.size, st.has(2));
var sym = Symbol("tag"), os = {}; os[sym] = 5; print(typeof sym, os[sym], sym.toString(), Object.keys(os).length);
print([1, 2, 3].includes(2), "abc".padStart(5, "*"), "ab".repeat(3), Object.assign({ a: 1 }, { b: 2 }).b, Array.isArray([]), [..."héy"].length);
print([10, 1, 5].find(v => v > 3), [1, 2, 3].reduce((a, b) => a + b, 0), Object.entries({ k: 1 }).join(), Number.isInteger(5.0), Math.trunc(-4.7), Math.sign(-3));
var log = []; Promise.resolve(1).then(v => log.push("then" + v)).then(() => print(log.join())); log.push("sync");
for (var v of "ab") log.push(v); print(log.join());
print(typeof BigInt, typeof Proxy, typeof Reflect, typeof WeakMap);
