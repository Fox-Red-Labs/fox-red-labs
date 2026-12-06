// Micro-benchmarks, same workloads as ports/lua/scripts/bench.lua. Timed inside the engine with cycles() (DWT counter) and millis().
// Output: BENCH <name> cycles=<n> ms=<n> result=<value>
function timeit(name, f) {
  gc(); gc();
  var c0 = cycles(), m0 = millis();
  var r = f();
  var c1 = cycles(), m1 = millis();
  print("BENCH " + name + " cycles=" + ((c1 - c0) >>> 0) + " ms=" + (m1 - m0) + " result=" + r);
}
function fib(n) { return n < 2 ? n : fib(n - 1) + fib(n - 2); }
timeit("fib25", function () { return fib(25); });
function fibu(n) { return n < 3 ? 1 : fibu(n - 1) + fibu(n - 2); }
timeit("fib23_ulisp_shape", function () { return fibu(23); });
timeit("loop_insert_100k", function () {
  var t = [], sum = 0;
  for (var i = 1; i <= 100000; i++) { t.push(i); if (t.length == 1000) { sum += t.length; t = []; } }
  return sum;
});
timeit("string_concat", function () {
  var s;
  for (var i = 1; i <= 20000; i++) s = "item" + i + ":" + (i * 2);
  var parts = [];
  for (var i = 1; i <= 500; i++) parts[i - 1] = "p" + i;
  return s.length + parts.join(",").length;
});
timeit("float_loop_100k", function () {
  var x = 0.0;
  for (var i = 1; i <= 100000; i++) x = x + (i * 0.5) / (i + 1.5);
  return x.toFixed(6);
});
timeit("float_math_20k", function () {
  var x = 0.0;
  for (var i = 1; i <= 20000; i++) x = x + Math.sin(i * 0.001) + Math.sqrt(i);
  return x.toFixed(4);
});
timeit("empty_loop_200k", function () { for (var i = 0; i < 200000; i++) { } return 200000; });
timeit("gc_full", function () {
  var keep = [];
  for (var i = 1; i <= 200; i++) keep[i - 1] = [i];
  gc();
  return keep.length;
});
timeit("tostring_20k", function () { var s; for (var i = 1; i <= 20000; i++) s = String(i); return s; });
timeit("concat_text_20k", function () { var a = "item", b = "40000", s; for (var i = 0; i < 20000; i++) s = a + b + a; return s.length; });
var h = heap();
print("BENCH heap_use=" + h[0] + " peak=" + h[1] + " size=" + h[2]);
print("BENCH done");
