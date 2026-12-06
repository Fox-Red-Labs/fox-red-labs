;; Fox Red Labs: memory.grow test. grow(n) adds n pages and returns the old size, or -1 when the runtime has no room. size() is in pages.
(module
  (memory 1 32)
  (func (export "grow") (param i32) (result i32) (memory.grow (local.get 0)))
  (func (export "size") (result i32) (memory.size))
  (func (export "touch") (param i32) (result i32) (i32.store (local.get 0) (i32.const 7)) (i32.load (local.get 0)))
)
