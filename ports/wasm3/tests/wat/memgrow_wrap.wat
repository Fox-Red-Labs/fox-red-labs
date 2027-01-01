;; 0xC0000000 one-byte pages, so memory.grow by 0x7FFFFFFF wraps a 32-bit sum (memgrow_test.c).
;; Custom page sizes: assemble with wasmtime wat2wasm (wabt.js 1.0.39 does not accept them).
(module
  (memory 3221225472 (pagesize 1))
  (func (export "grow") (param i32) (result i32)
    local.get 0
    memory.grow)
  (func (export "size") (result i32)
    memory.size))
