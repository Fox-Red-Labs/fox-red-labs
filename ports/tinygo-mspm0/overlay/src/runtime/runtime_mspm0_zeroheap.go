//go:build mspm0g351x && !nozeroheap

package runtime

import "unsafe"

//go:extern _heap_start
var _heapStartSym [0]byte

//go:extern _heap_end
var _heapEndSym [0]byte

// Write every heap word once. A Zephyr image on this board stopped in the SRAM double-error NMI (SYSCTL NMIIIDX SRAMDED); the README says whether this program needs it.
func zeroHeap() {
	p := uintptr(unsafe.Pointer(&_heapStartSym))
	e := uintptr(unsafe.Pointer(&_heapEndSym))
	for ; p+4 <= e; p += 4 {
		*(*uint32)(unsafe.Pointer(p)) = 0
	}
}
