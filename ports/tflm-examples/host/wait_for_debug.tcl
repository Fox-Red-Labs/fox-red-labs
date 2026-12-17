# Wait-for-debug halt for the LP-AM13E230 over plain SWD (AM13.dap from am13e230/tools/openocd-swd.cfg). Register sequence as in
# the Digital Lab's pwrap.js waitForDebug (taken from CCStudio's own debug-server log). Writes nothing to flash.
proc ap4r {a} { return [AM13.dap apreg 4 $a] }
proc ap4w {a v} { AM13.dap apreg 4 $a $v }
proc mrd {addr} { AM13.dap apreg 0 0x0 0x23000002; AM13.dap apreg 0 0x4 $addr; return [AM13.dap apreg 0 0xC] }
proc mwr {addr v} { AM13.dap apreg 0 0x0 0x23000002; AM13.dap apreg 0 0x4 $addr; AM13.dap apreg 0 0xC $v }
proc wfd {} {
  for {set i 0} {$i < 10} {incr i} {
    ap4w 0xF0 [expr {[ap4r 0xF0] | 1}]
    ap4w 0x00 [expr {[ap4r 0x00] | 0x4000}]
    ap4w 0xF0 [expr {[ap4r 0xF0] | 1}]
  }
  sleep 150
  foreach v {0x002C4027 0x000C6027 0x000C602F} { ap4w 0x00 $v }
  mwr 0xE000EDF0 0xA05F0001
  mwr 0xE000EDFC [expr {[mrd 0xE000EDFC] | 1}]
  for {set i 0} {$i < 10} {incr i} { mwr 0xE000EDF0 0xA05F0003 }
  foreach v {0x000C202F 0x0048202F 0x0008602F} { ap4w 0x00 $v; sleep 20 }
  ap4w 0x00 0x00120008
  for {set i 0} {$i < 50} {incr i} {
    set d [mrd 0xE000EDF0]
    if {$d & 0x20000} { echo [format "halted: DHCSR 0x%08X" $d]; return 1 }
    sleep 10
  }
  echo "not halted"; return 0
}
proc rdpc {} { mwr 0xE000EDF4 0x0000000F; return [mrd 0xE000EDF8] }
proc runto {addr} {
  mwr 0xE0002000 0x00000003
  mwr 0xE0002008 [expr {($addr & 0xFFFFFFFE) | 1}]
  mwr 0xE000EDF0 0xA05F0001
  for {set i 0} {$i < 100} {incr i} {
    set d [mrd 0xE000EDF0]
    if {$d & 0x20000} { echo [format "runto %08x: halted PC %08x DHCSR %08x" $addr [rdpc] $d]; return 1 }
    sleep 10
  }
  echo [format "runto %08x: not reached, DHCSR %08x CFSR %08x HFSR %08x" $addr [mrd 0xE000EDF0] [mrd 0xE000ED28] [mrd 0xE000ED2C]]; return 0
}
proc rdreg {n} { mwr 0xE000EDF4 $n; return [mrd 0xE000EDF8] }
proc dumpregs {} {
  foreach {n name} {0 r0 1 r1 2 r2 3 r3 12 r12 13 sp 14 lr 15 pc 16 xpsr 17 msp 18 psp} { echo [format "%-5s %08x" $name [rdreg $n]] }
  echo [format "DHCSR %08x DFSR %08x CFSR %08x HFSR %08x MMFAR %08x BFAR %08x SHCSR %08x" [mrd 0xE000EDF0] [mrd 0xE000ED30] [mrd 0xE000ED28] [mrd 0xE000ED2C] [mrd 0xE000ED34] [mrd 0xE000ED38] [mrd 0xE000ED24]]
}
proc restart_run {} {
  echo [format "DPREC0 before %08x" [ap4r 0x00]]
  ap4w 0x00 [expr {([ap4r 0x00] & ~0x4000) | 0x20000}]
  ap4w 0xF0 [expr {[ap4r 0xF0] | 1}]
  sleep 300
  echo [format "DPREC0 after %08x SPREC %08x" [ap4r 0x00] [ap4r 0xF0]]
}
