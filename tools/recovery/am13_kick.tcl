# After wfd: start the program in flash by hand (VTOR 0, MSP and PC from flash words 0 and 1). No flash writes.
proc wreg {n v} { mwr 0xE000EDF8 $v; mwr 0xE000EDF4 [expr {0x10000 | $n}]; sleep 5 }
proc kick {} {
  set sp [mrd 0x0]; set pc [mrd 0x4]
  echo [format "flash vectors: SP %08x PC %08x" $sp $pc]
  mwr 0xE000ED08 0x0
  wreg 17 $sp; wreg 13 $sp; wreg 15 [expr {$pc & 0xFFFFFFFE}]; wreg 16 0x01000000; wreg 14 0xFFFFFFFF
  echo [format "set: VTOR %08x MSP %08x PC %08x XPSR %08x" [mrd 0xE000ED08] [rdreg 17] [rdreg 15] [rdreg 16]]
  mwr 0xE000EDFC 0x0
  mwr 0xE000EDF0 0xA05F0001
  sleep 300
  echo [format "after run 300 ms: DHCSR %08x" [mrd 0xE000EDF0]]
  mwr 0xE000EDF0 0xA05F0000
}
