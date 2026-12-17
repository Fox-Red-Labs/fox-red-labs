// proof.go: goroutines, channels, sleeps and the garbage collector on the LP-MSPM0G3519, with one line per check on the console.
package main

import (
	"machine"
	"runtime"
	"time"
)

var passes, fails int

func report(name string, ok bool, detail string) {
	if ok {
		passes++
		println("TGPROOF PASS", name, detail)
	} else {
		fails++
		println("TGPROOF FAIL", name, detail)
	}
}

func checkPingPong() {
	const n = 2000
	a := make(chan int)
	b := make(chan int)
	go func() {
		for v := range a {
			b <- v + 1
		}
		close(b)
	}()
	bad := 0
	t0 := time.Now()
	for i := 0; i < n; i++ {
		a <- i
		if <-b != i+1 {
			bad++
		}
	}
	el := time.Since(t0)
	close(a)
	report("pingpong", bad == 0, "round_trips="+itoa(n)+" bad="+itoa(bad)+" ns_per_round_trip="+itoa(int(el.Nanoseconds()/n)))
}

func checkSleep() {
	ok := true
	detail := ""
	for _, ms := range []int{1, 5, 20, 100} {
		reps := 10
		if ms == 1 {
			reps = 100
		}
		t0 := time.Now()
		for i := 0; i < reps; i++ {
			time.Sleep(time.Duration(ms) * time.Millisecond)
		}
		us := int(time.Since(t0).Microseconds())
		want := ms * reps * 1000
		// a sleep never ends early and, with a 1 ms tick and a polling tail, ends within 150 us of its deadline
		if us < want || us > want+reps*150 {
			ok = false
		}
		detail += " sleep" + itoa(ms) + "ms_x" + itoa(reps) + "_us=" + itoa(us)
	}
	report("sleep", ok, detail)
}

type node struct {
	next *node
	data [28]byte
}

func checkAlloc() {
	var ms0, ms1 runtime.MemStats
	runtime.GC()
	runtime.ReadMemStats(&ms0)
	var head *node
	for i := 0; i < 400; i++ {
		nd := &node{next: head}
		for j := range nd.data {
			nd.data[j] = byte(i + j)
		}
		head = nd
		// garbage between the kept nodes
		g := make([]byte, 200)
		g[0] = byte(i)
	}
	for r := 0; r < 20; r++ {
		for i := 0; i < 500; i++ {
			g := make([]byte, 64)
			g[63] = byte(i)
		}
	}
	runtime.GC()
	runtime.ReadMemStats(&ms1)
	bad := 0
	i := 399
	for p := head; p != nil; p = p.next {
		for j := range p.data {
			if p.data[j] != byte(i+j) {
				bad++
			}
		}
		i--
	}
	kept := int(ms1.HeapAlloc) - int(ms0.HeapAlloc)
	report("alloc", bad == 0 && i == -1 && kept < 40000,
		"nodes=400 bad="+itoa(bad)+" mallocs="+itoa(int(ms1.Mallocs-ms0.Mallocs))+" kept_bytes="+itoa(kept)+" heap_sys="+itoa(int(ms1.HeapSys)))
}

func checkSwitch() {
	const n = 10000
	ready := make(chan struct{})
	start := make(chan struct{})
	done := make(chan struct{})
	worker := func() {
		ready <- struct{}{}
		<-start
		for i := 0; i < n; i++ {
			runtime.Gosched()
		}
		done <- struct{}{}
	}
	go worker()
	go worker()
	// both workers are running and parked on start before the clock starts
	<-ready
	<-ready
	t0 := time.Now()
	close(start)
	<-done
	<-done
	el := time.Since(t0)
	per := int(el.Nanoseconds() / (2 * n))
	report("switch", per > 0 && per < 100000, "switches="+itoa(2*n)+" ns_per_switch="+itoa(per))
}

func itoa(v int) string {
	if v == 0 {
		return "0"
	}
	neg := v < 0
	if neg {
		v = -v
	}
	var b [12]byte
	i := len(b)
	for v > 0 {
		i--
		b[i] = byte('0' + v%10)
		v /= 10
	}
	if neg {
		i--
		b[i] = '-'
	}
	return string(b[i:])
}

func main() {
	boot := time.Now()
	led := machine.LED
	led.Configure(machine.PinConfig{Mode: machine.PinOutput})
	time.Sleep(200 * time.Millisecond) // the host opens the port
	println("TGPROOF banner tinygo-mspm0 cpu_hz=" + itoa(int(machine.CPUFrequency())) + " arch=" + runtime.GOARCH)
	passes++
	checkPingPong()
	checkSleep()
	checkAlloc()
	checkSwitch()
	println("TGPROOF done pass="+itoa(passes), "fail="+itoa(fails))
	// one line a second, scheduled against absolute time so the print cost does not stretch the period; the host fits these against its own clock
	level := false
	next := time.Now()
	for n := 0; ; n++ {
		next = next.Add(time.Second)
		time.Sleep(time.Until(next))
		level = !level
		led.Set(level)
		println("TGPROOF tick", n, int(time.Since(boot).Microseconds()))
	}
}
