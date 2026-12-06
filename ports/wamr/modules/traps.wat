;; Fox Red Labs: functions that trap, for WebAssembly runtimes. A runtime must report the trap and stay usable.
;; div(a,b) signed divide (b=0: divide by zero; -2147483648 / -1: overflow)   rem(a,b) signed remainder (b=0: trap)
;; oob(addr) 32-bit load from a 64 kB memory (addr > 65532: out of bounds)    unreach() the unreachable instruction
;; recurse(n) recursion n deep, returns n; very deep recursion exhausts the stack
;; f2i(bits) reinterpret as f32, truncate to i32 (NaN or out of range traps)
;; icall(i) call_indirect through a table of 2: slot 0 has the right type (returns 100), slot 1 the wrong type, slot 2 is outside the table
(module
  (type $t_i_i (func (param i32) (result i32)))
  (type $t_v (func))
  (memory 1)
  (table 2 funcref)
  (func $f0 (type $t_i_i) (i32.add (local.get 0) (i32.const 100)))
  (func $f1 (type $t_v))
  (elem (i32.const 0) $f0 $f1)
  (func (export "div") (param i32 i32) (result i32) (i32.div_s (local.get 0) (local.get 1)))
  (func (export "rem") (param i32 i32) (result i32) (i32.rem_s (local.get 0) (local.get 1)))
  (func (export "oob") (param i32) (result i32) (i32.load (local.get 0)))
  (func (export "unreach") (result i32) (unreachable))
  (func $rec (export "recurse") (param i32) (result i32)
    (if (result i32) (i32.eqz (local.get 0))
      (then (i32.const 0))
      (else (i32.add (i32.const 1) (call $rec (i32.sub (local.get 0) (i32.const 1)))))))
  (func (export "f2i") (param i32) (result i32) (i32.trunc_f32_s (f32.reinterpret_i32 (local.get 0))))
  (func (export "icall") (param i32) (result i32) (call_indirect (type $t_i_i) (i32.const 0) (local.get 0)))
)
