# Debug-port helpers for the LP-AM13E230 (needs am13_dap_only.cfg first): dumpall, poll <n>, dbg_sysrst. Reads only, except dbg_sysrst.
# dbg_sysrst: PWRAP (AP4) DPREC0 clear bit 14, set bit 17, SPREC |= 1 = a debug system reset.
proc rd {ap off name} { if {[catch {AM13.dap apreg $ap $off} r]} { echo "$name AP$ap+[format 0x%02X $off] ERR $r" } else { echo "$name AP$ap+[format 0x%02X $off] = $r" } }
proc dumpall {} {
  if {[catch {AM13.dap dpreg 0x4} r]} {echo "DP CTRL/STAT ERR $r"} else {echo "DP CTRL/STAT = $r"}
  foreach ap {0 1 2 3 4} { rd $ap 0xFC IDR }
  rd 1 0x00 CFGAP_IDCODE; rd 1 0x04 CFGAP_USERCODE; rd 1 0x08 CFGAP_DBGVER; rd 1 0x0C CFGAP_SYSCTLSTAT; rd 1 0x10 CFGAP_BOOTDIAG; rd 1 0x14 CFGAP_LIFECYCLE
  rd 4 0x00 PWRAP_DPREC0; rd 4 0x04 PWRAP_DPREC1; rd 4 0xF0 PWRAP_SPREC
  rd 0 0x00 AHBAP_CSW
}
proc poll {n} { for {set i 0} {$i < $n} {incr i} {
  if {[catch {AM13.dap apreg 0 0xFC} a]} {set a ERR}
  if {[catch {AM13.dap apreg 1 0x10} b]} {set b ERR}
  if {[catch {AM13.dap apreg 4 0x00} c]} {set c ERR}
  echo "t=[clock milliseconds] AP0IDR=$a BOOTDIAG=$b DPREC0=$c"; sleep 200 } }
proc dbg_sysrst {} { AM13.dap apreg 4 0x00 [expr {([AM13.dap apreg 4 0x00] & ~0x4000) | 0x20000}]; AM13.dap apreg 4 0xF0 [expr {[AM13.dap apreg 4 0xF0] | 1}]; echo "debug SYSRST requested" }
