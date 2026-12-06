;; Fox Red Labs: declares 100 pages (6.4 MB) of memory. A runtime without that much room must refuse to instantiate it and carry on.
(module
  (memory 100)
  (func (export "one") (result i32) (i32.const 1))
)
