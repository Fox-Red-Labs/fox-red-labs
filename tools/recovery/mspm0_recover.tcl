# MSPM0 recovery ladder, step 1 to 4 (nothing is written to flash or NONMAIN). Run by mspm0_recover.sh.
# Needs the Tcl variables PWRAP (index of the power access port, IDR 0x002E0002) and DAP (the dap name) set before sourcing.
# The wait-for-debug sequence is TI's (CCStudio's mspm0*.gel, MSPM0_ResetCtl_WaitForDebug): SPREC |= 1, DPREC0 |= 0x4000, SPREC |= 1,
# repeated 10 times; it holds the core in reset with the memory port up. Then debug enable and a vector catch on reset (DHCSR, DEMCR),
# then the hold is released and the core stops at its first instruction. Worked out on the MSPM0C1104 and MSPM0G5187.
proc rd {addr} { $::DAP apreg 0 0x0 0x23000002; $::DAP apreg 0 0x4 $addr; return [$::DAP apreg 0 0xC] }
proc wr {addr v} { $::DAP apreg 0 0x0 0x23000002; $::DAP apreg 0 0x4 $addr; $::DAP apreg 0 0xC $v }
proc say {n text} { echo "STEP $n: $text" }
proc try {script} { if {[catch {uplevel 1 $script} e]} { return "(failed: $e)" } ; return $e }

init
say 1 [format "debug port answers: SWD DPIDR read (see the DPIDR line above); probe %s" $::SERIAL]
adapter deassert srst
sleep 500
say 2 "nRST released through the probe (a held reset line looks like 'Examination failed')"
set scan ""
foreach a {0 1 2 3 4 5} { if {[catch {set v [$::DAP apreg $a 0xFC]} e]} { append scan [format " AP%d=none" $a] } else { append scan [format " AP%d=%08X" $a $v] } }
say 3 "access ports:$scan (memory port 0x84770001, power port 0x002E0002)"
for {set i 0} {$i < 10} {incr i} {
  catch {$::DAP apreg $::PWRAP 0xF0 [expr {[$::DAP apreg $::PWRAP 0xF0] | 1}]}
  catch {$::DAP apreg $::PWRAP 0x00 [expr {[$::DAP apreg $::PWRAP 0x00] | 0x4000}]}
  catch {$::DAP apreg $::PWRAP 0xF0 [expr {[$::DAP apreg $::PWRAP 0xF0] | 1}]}
}
sleep 100
say 4 [format "wait-for-debug hold: memory port IDR %s" [try {format 0x%08X [$::DAP apreg 0 0xFC]}]]
catch {wr 0xE000EDF0 0xA05F0001; wr 0xE000EDFC 0x00000001}
catch {$::DAP apreg $::PWRAP 0x00 [expr {[$::DAP apreg $::PWRAP 0x00] & ~0x4000}]}
sleep 100
set dh [try {rd 0xE000EDF0}]; set df [try {rd 0xE000ED30}]
say 5 [format "released: DHCSR %s (bit 17 set = halted), DFSR %s (8 = vector catch)" [expr {[string is integer -strict $dh] ? [format 0x%08X $dh] : $dh}] [expr {[string is integer -strict $df] ? [format 0x%08X $df] : $df}]]
set sp [try {rd 0x0}]; set rv [try {rd 0x4}]
say 6 [format "vector table in flash: SP %s reset vector %s (0xFFFFFFFF = blank flash)" [expr {[string is integer -strict $sp] ? [format 0x%08X $sp] : $sp}] [expr {[string is integer -strict $rv] ? [format 0x%08X $rv] : $rv}]]
catch {wr 0xE000EDF4 0x0000000F; sleep 10; set pc [rd 0xE000EDF8]; say 7 [format "halted core: PC 0x%08X" $pc]}
set rc [try {rd 0x400B0220}]
say 8 [format "reset cause (SYSCTL RSTCAUSE, read-to-clear): %s" [expr {[string is integer -strict $rc] ? [format 0x%02X [expr {$rc & 0x1f}]] : $rc}]]
shutdown
