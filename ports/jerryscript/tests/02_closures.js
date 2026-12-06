function counter() { var c = 0; return function () { return ++c; }; }
var c1 = counter(), c2 = counter();
c1(); c1(); c2();
print(c1(), c2());
var adders = []; for (var i = 0; i < 3; i++) { adders.push((function (k) { return function (x) { return x + k; }; })(i)); }
print(adders[0](10), adders[1](10), adders[2](10));
function curry(f) { return function (a) { return function (b) { return f(a, b); }; }; }
print(curry(Math.max)(4)(9));
var obj = { v: 5, get: function () { return this.v; } };
var g = obj.get; var bound = g.bind({ v: 99 });
print(obj.get(), bound(), g.call({ v: 7 }), g.apply({ v: 8 }, []));
function fact(n) { return n <= 1 ? 1 : n * fact(n - 1); } print(fact(10), fact(15));
var memo = {}; function fibm(n) { if (n < 2) return n; if (memo[n]) return memo[n]; return memo[n] = fibm(n - 1) + fibm(n - 2); } print(fibm(50));
(function () { var hidden = "secret"; print(typeof hidden, typeof globalThis.hidden); })();
let lets = []; for (let j = 0; j < 3; j++) lets.push(() => j); print(lets.map(f => f()).join());
