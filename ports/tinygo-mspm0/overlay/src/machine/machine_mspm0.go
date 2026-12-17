//go:build mspm0g351x

package machine

import (
	"device/ti"
	"runtime/interrupt"
	"unsafe"
)

const deviceName = ti.Device

// CPUFrequency returns the core clock: SYSOSC at its reset frequency.
func CPUFrequency() uint32 { return 32_000_000 }

const (
	portA = 0
	portB = 32
	portC = 64
)

// The three GPIO ports are 0x2000 apart on this chip.
func gpioPort(p Pin) *ti.GPIO_Type {
	switch p >> 5 {
	case 0:
		return ti.GPIOA
	case 1:
		return ti.GPIOB
	default:
		return ti.GPIOC
	}
}

const (
	PinInput PinMode = iota
	PinInputPullup
	PinInputPulldown
	PinOutput
)

func delayCycles(n int) {
	for i := 0; i < n; i++ {
		arm_nop()
	}
}

//go:noinline
func arm_nop() {}

var powered bool

// enablePower turns on the GPIO ports and resets nothing; the key in bits 31:24 allows the write.
func enablePower() {
	if powered {
		return
	}
	ti.GPIOA.GPRCM_PWREN.Set(ti.PWREN_KEY_ENABLE)
	ti.GPIOB.GPRCM_PWREN.Set(ti.PWREN_KEY_ENABLE)
	ti.GPIOC.GPRCM_PWREN.Set(ti.PWREN_KEY_ENABLE)
	delayCycles(64)
	powered = true
}

// Configure sets the pin direction and pull. The pin is connected to its GPIO function (PF 1).
func (p Pin) Configure(config PinConfig) {
	if p == NoPin || int(p) >= len(pincm) || pincm[p] == 0 {
		return
	}
	enablePower()
	reg := &ti.IOMUX.PINCM[pincm[p]-1]
	port := gpioPort(p)
	bit := uint32(1) << (uint32(p) & 31)
	switch config.Mode {
	case PinOutput:
		reg.Set(ti.PINCM_PC_CONNECTED | 1)
		port.DOESET31_0.Set(bit)
	case PinInputPullup:
		reg.Set(ti.PINCM_PC_CONNECTED | ti.PINCM_INENA | ti.PINCM_PIPU | 1)
		port.DOECLR31_0.Set(bit)
	case PinInputPulldown:
		reg.Set(ti.PINCM_PC_CONNECTED | ti.PINCM_INENA | ti.PINCM_PIPD | 1)
		port.DOECLR31_0.Set(bit)
	default:
		reg.Set(ti.PINCM_PC_CONNECTED | ti.PINCM_INENA | 1)
		port.DOECLR31_0.Set(bit)
	}
}

// Set drives the pin high or low.
func (p Pin) Set(high bool) {
	port := gpioPort(p)
	bit := uint32(1) << (uint32(p) & 31)
	if high {
		port.DOUTSET31_0.Set(bit)
	} else {
		port.DOUTCLR31_0.Set(bit)
	}
}

// Get reports whether the pin input reads high.
func (p Pin) Get() bool {
	return gpioPort(p).DIN31_0.Get()&(1<<(uint32(p)&31)) != 0
}

// Toggle flips the output latch.
func (p Pin) Toggle() {
	gpioPort(p).DOUTTGL31_0.Set(1 << (uint32(p) & 31))
}

// UART0 is on PA10 (TX) and PA11 (RX), which the XDS110 probe carries to its first serial port.
type UART struct {
	Buffer *RingBuffer
	Bus    *ti.UART_Type
	irq    interrupt.Interrupt
}

var (
	UART0       = &_UART0
	_UART0      = UART{Buffer: NewRingBuffer(), Bus: ti.UART0}
	DefaultUART = UART0
)

const (
	UART_TX_PIN = PA10
	UART_RX_PIN = PA11
	LED_RED     = PA0
	LED_B       = PB22
	LED_G       = PB26
	LED_R       = PB27
	LED         = LED_G
)

func init() {
	UART0.irq = interrupt.New(ti.IRQ_UART0, handleUART0)
}

// Configure sets 8N1 at the given baud rate (default 115200) on PA10 and PA11.
func (uart *UART) Configure(config UARTConfig) {
	if config.BaudRate == 0 {
		config.BaudRate = 115200
	}
	enablePower()
	u := uart.Bus
	u.GPRCM_PWREN.Set(ti.PWREN_KEY_ENABLE)
	delayCycles(64)
	// UART0 TX and RX are peripheral function 2 on PA10 (PINCM21) and PA11 (PINCM22).
	ti.IOMUX.PINCM[pincm[PA10]-1].Set(ti.PINCM_PC_CONNECTED | 2)
	ti.IOMUX.PINCM[pincm[PA11]-1].Set(ti.PINCM_PC_CONNECTED | ti.PINCM_INENA | 2)

	u.CTL0.Set(0) // disabled, 16x oversampling, normal mode
	u.CLKSEL.Set(ti.UART_CLKSEL_BUSCLK)
	u.CLKDIV.Set(0)
	uart.SetBaudRate(config.BaudRate)
	u.LCRH.Set(ti.UART_LCRH_WLEN_8)
	u.CTL0.Set(ti.UART_CTL0_RXE | ti.UART_CTL0_TXE | ti.UART_CTL0_FEN)
	u.CPU_INT_IMASK.Set(ti.UART_IMASK_RXINT | ti.UART_IMASK_RTOUT)
	u.CTL0.SetBits(ti.UART_CTL0_ENABLE)
	uart.irq.SetPriority(0x80)
	uart.irq.Enable()
}

// SetBaudRate sets the divisor from the 32 MHz bus clock (16x oversampling), rounded to 1/64.
func (uart *UART) SetBaudRate(br uint32) {
	n := (CPUFrequency()*8/br + 1) / 2
	en := uart.Bus.CTL0.HasBits(ti.UART_CTL0_ENABLE)
	uart.Bus.CTL0.ClearBits(ti.UART_CTL0_ENABLE)
	uart.Bus.IBRD.Set(n >> 6)
	uart.Bus.FBRD.Set(n & 63)
	if en {
		uart.Bus.CTL0.SetBits(ti.UART_CTL0_ENABLE)
	}
}

func handleUART0(interrupt.Interrupt) {
	UART0.service()
}

func (uart *UART) service() {
	for !uart.Bus.STAT.HasBits(ti.UART_STAT_RXFE) {
		uart.Buffer.Put(byte(uart.Bus.RXDATA.Get()))
	}
	uart.Bus.CPU_INT_ICLR.Set(ti.UART_ICLR_RXINT | ti.UART_IMASK_RTOUT)
}

func (uart *UART) writeByte(c byte) error {
	for uart.Bus.STAT.HasBits(ti.UART_STAT_TXFF) {
	}
	uart.Bus.TXDATA.Set(uint32(c))
	return nil
}

func (uart *UART) flush() {
	for uart.Bus.STAT.HasBits(ti.UART_STAT_BUSY) {
	}
}

var _ = unsafe.Pointer(nil)
