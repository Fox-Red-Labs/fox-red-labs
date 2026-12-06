;; Fox Red Labs: integer and floating-point test functions for WebAssembly runtimes. One 64 kB page of linear memory, no imports.
;; sort(n)   fill n (<=16000) 32-bit values with an LCG, insertion sort, return sum(a[i]*(i+1)); -1 if not sorted
;; sieve(n)  count the primes below n (<=65000), one byte per number
;; crc32(n)  fill n (<=60000) bytes with an LCG, bitwise CRC-32 (no table), return the CRC
;; basel(n)  f64 sum of 1/(i*i), i = 1..n, returned as floor(sum * 1e9)
;; gcd(a,b)  Euclid on unsigned 32-bit values
(module
  (memory (export "memory") 1)

  (func $sort (export "sort") (param $n i32) (result i32)
    (local $i i32) (local $j i32) (local $x i32) (local $v i32) (local $s i32)
    ;; fill
    (local.set $x (i32.const 12345))
    (block $fd (loop $fl
      (br_if $fd (i32.ge_u (local.get $i) (local.get $n)))
      (local.set $x (i32.add (i32.mul (local.get $x) (i32.const 1664525)) (i32.const 1013904223)))
      (i32.store (i32.shl (local.get $i) (i32.const 2)) (i32.shr_u (local.get $x) (i32.const 8)))
      (local.set $i (i32.add (local.get $i) (i32.const 1)))
      (br $fl)))
    ;; insertion sort
    (local.set $i (i32.const 1))
    (block $sd (loop $sl
      (br_if $sd (i32.ge_u (local.get $i) (local.get $n)))
      (local.set $v (i32.load (i32.shl (local.get $i) (i32.const 2))))
      (local.set $j (local.get $i))
      (block $id (loop $il
        (br_if $id (i32.eqz (local.get $j)))
        (br_if $id (i32.le_u (i32.load (i32.shl (i32.sub (local.get $j) (i32.const 1)) (i32.const 2))) (local.get $v)))
        (i32.store (i32.shl (local.get $j) (i32.const 2)) (i32.load (i32.shl (i32.sub (local.get $j) (i32.const 1)) (i32.const 2))))
        (local.set $j (i32.sub (local.get $j) (i32.const 1)))
        (br $il)))
      (i32.store (i32.shl (local.get $j) (i32.const 2)) (local.get $v))
      (local.set $i (i32.add (local.get $i) (i32.const 1)))
      (br $sl)))
    ;; check sorted and checksum
    (local.set $i (i32.const 0)) (local.set $s (i32.const 0))
    (block $cd (loop $cl
      (br_if $cd (i32.ge_u (local.get $i) (local.get $n)))
      (local.set $v (i32.load (i32.shl (local.get $i) (i32.const 2))))
      (if (i32.gt_u (local.get $i) (i32.const 0))
        (then (if (i32.gt_u (i32.load (i32.shl (i32.sub (local.get $i) (i32.const 1)) (i32.const 2))) (local.get $v))
          (then (return (i32.const -1))))))
      (local.set $s (i32.add (local.get $s) (i32.mul (local.get $v) (i32.add (local.get $i) (i32.const 1)))))
      (local.set $i (i32.add (local.get $i) (i32.const 1)))
      (br $cl)))
    (local.get $s))

  (func $sieve (export "sieve") (param $n i32) (result i32)
    (local $i i32) (local $j i32) (local $c i32)
    (block $zd (loop $zl                        ;; clear n bytes
      (br_if $zd (i32.ge_u (local.get $i) (local.get $n)))
      (i32.store8 (local.get $i) (i32.const 0))
      (local.set $i (i32.add (local.get $i) (i32.const 1)))
      (br $zl)))
    (local.set $i (i32.const 2))
    (block $od (loop $ol
      (br_if $od (i32.ge_u (local.get $i) (local.get $n)))
      (if (i32.eqz (i32.load8_u (local.get $i)))
        (then
          (local.set $c (i32.add (local.get $c) (i32.const 1)))
          (local.set $j (i32.mul (local.get $i) (local.get $i)))
          (block $id (loop $il
            (br_if $id (i32.ge_u (local.get $j) (local.get $n)))
            (i32.store8 (local.get $j) (i32.const 1))
            (local.set $j (i32.add (local.get $j) (local.get $i)))
            (br $il)))))
      (local.set $i (i32.add (local.get $i) (i32.const 1)))
      (br $ol)))
    (local.get $c))

  (func $crc32 (export "crc32") (param $n i32) (result i32)
    (local $i i32) (local $k i32) (local $x i32) (local $c i32)
    (local.set $x (i32.const 777))
    (block $fd (loop $fl
      (br_if $fd (i32.ge_u (local.get $i) (local.get $n)))
      (local.set $x (i32.add (i32.mul (local.get $x) (i32.const 1664525)) (i32.const 1013904223)))
      (i32.store8 (local.get $i) (i32.shr_u (local.get $x) (i32.const 16)))
      (local.set $i (i32.add (local.get $i) (i32.const 1)))
      (br $fl)))
    (local.set $c (i32.const -1)) (local.set $i (i32.const 0))
    (block $bd (loop $bl
      (br_if $bd (i32.ge_u (local.get $i) (local.get $n)))
      (local.set $c (i32.xor (local.get $c) (i32.load8_u (local.get $i))))
      (local.set $k (i32.const 0))
      (block $kd (loop $kl
        (br_if $kd (i32.ge_u (local.get $k) (i32.const 8)))
        (local.set $c (i32.xor (i32.shr_u (local.get $c) (i32.const 1))
                               (i32.and (i32.const 0xEDB88320) (i32.sub (i32.const 0) (i32.and (local.get $c) (i32.const 1))))))
        (local.set $k (i32.add (local.get $k) (i32.const 1)))
        (br $kl)))
      (local.set $i (i32.add (local.get $i) (i32.const 1)))
      (br $bl)))
    (i32.xor (local.get $c) (i32.const -1)))

  (func $basel (export "basel") (param $n i32) (result i32)
    (local $i i32) (local $s f64) (local $d f64)
    (local.set $i (i32.const 1))
    (block $d (loop $l
      (br_if $d (i32.gt_u (local.get $i) (local.get $n)))
      (local.set $d (f64.convert_i32_u (local.get $i)))
      (local.set $s (f64.add (local.get $s) (f64.div (f64.const 1) (f64.mul (local.get $d) (local.get $d)))))
      (local.set $i (i32.add (local.get $i) (i32.const 1)))
      (br $l)))
    (i32.trunc_f64_s (f64.floor (f64.mul (local.get $s) (f64.const 1e9)))))

  (func $gcd (export "gcd") (param $a i32) (param $b i32) (result i32)
    (local $t i32)
    (block $d (loop $l
      (br_if $d (i32.eqz (local.get $b)))
      (local.set $t (i32.rem_u (local.get $a) (local.get $b)))
      (local.set $a (local.get $b))
      (local.set $b (local.get $t))
      (br $l)))
    (local.get $a))
)
