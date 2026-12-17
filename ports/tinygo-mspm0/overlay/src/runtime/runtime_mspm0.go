//go:build mspm0g351x

package runtime

import (
	"device/arm"
	"device/ti"
)

// The CPU runs from SYSOSC at its reset frequency, 32 MHz. No PLL is started.
func sysTickFrequency() uint32 {
	return 32_000_000
}

func init() {
	_ = ti.Device
	initSysTick()
	arm.EnableInterrupts(0)
	initStdio()
}

//export Reset_Handler
func main() {
	preinit()
	zeroHeap()
	run()
	exit(0)
}
