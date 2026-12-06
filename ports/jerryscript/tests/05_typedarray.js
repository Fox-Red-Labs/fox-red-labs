var u8 = new Uint8Array(4); u8[0] = 255; u8[1] = 256; u8[2] = -1; u8[3] = 3.9;
print(u8.join(), u8.length, u8.byteLength);
var f32 = new Float32Array([1.5, 2.25, 0.1]); print(f32[0], f32[1], f32[2] === 0.1, Math.fround(0.1) === f32[2]);
var buf = new ArrayBuffer(8), dv = new DataView(buf); dv.setUint32(0, 0x01020304); dv.setUint16(4, 0xBEEF, true);
var b8 = new Uint8Array(buf); print(b8.join(), dv.getUint16(4, true).toString(16), dv.getInt8(5));
var i16 = Int16Array.from([1, 2, 3, 40000]); print(i16.join(), i16.map(function (x) { return x * 2; }).join(), i16.subarray(1, 3).join());
var sum = 0, big = new Uint32Array(2000); for (var i = 0; i < big.length; i++) big[i] = i * i; for (var i = 0; i < big.length; i++) sum += big[i] % 7; print(sum);
