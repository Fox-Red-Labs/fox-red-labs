package main

import (
	"machine"
	"time"
)

func main() {
	led := machine.LED
	led.Configure(machine.PinConfig{Mode: machine.PinOutput})
	level := false
	for i := 0; ; i++ {
		level = !level
		led.Set(level)
		println("hello from TinyGo on the MSPM0G3519", i)
		time.Sleep(500 * time.Millisecond)
	}
}
