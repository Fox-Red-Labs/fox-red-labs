// Allocate far more than the heap holds, keeping only a rolling window alive, so the collector must run.
var keep = [], checksum = 0, total = 0;
for (var i = 0; i < 6000; i++) {
  var rec = { id: i, tag: "item-" + i, data: [i, i + 1, i + 2, i + 3, i + 4, i + 5, i + 6, i + 7] };
  total += 8 * 8 + 80;
  keep.push(rec); if (keep.length > 40) keep.shift();
  checksum = (checksum + rec.data[7] + rec.tag.length) % 1000003;
}
print("checksum", checksum, "alive", keep.length, "oldest", keep[0].id);
var strs = []; for (var j = 0; j < 400; j++) { var s = ""; for (var k = 0; k < 20; k++) s += String.fromCharCode(97 + (j + k) % 26); strs.push(s); if (strs.length > 25) strs.shift(); }
print(strs[0], strs[24], strs.length);
var cyc = 0; for (var c = 0; c < 3000; c++) { var a = { n: c }, b = { a: a }; a.b = b; cyc += a.b.a.n % 3; } print("cycles", cyc);
var h = heap(); gc(); var h2 = heap();
print("heap size ok", h[2] > 60000, "grew past the heap", total > h[2], "collected", h2[0] <= h[0], "peak kept", h2[1] >= h2[0]);
