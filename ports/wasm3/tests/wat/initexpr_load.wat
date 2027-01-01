;; A global whose initialiser loads from memory: a loader must reject it (initexpr_test.c).
;; Invalid Wasm on purpose, so no validator: assemble with wasmtime wat2wasm.
(module
  (memory 1)
  (global i32
    i32.const 0
    i32.load))
