# SACI PROG_MAIN_SECTOR of 16 bytes of 0xF0 into one sector that is blank in the backup, read back, then erase it.
# R = scratch folder, N = run number. Sector 0xE6800 (sector 461).
set R $::env(R); set N $::env(N)
set A 0xE6800
proc ms {} { return [clock milliseconds] }
proc hex16 {file} { set f [open $file rb]; set d [read $f 16]; close $f; binary scan $d H* h; return $h }
proc allff {file} { set f [open $file rb]; set d [read $f]; close $f; return [expr {[string length [string map [list [binary format c -1] {}] $d]] == 0}] }
init
reset halt
flash probe 0
flash read_bank 0 $R/p$N-before.bin $A 0x800
echo "run $N before: blank=[allff $R/p$N-before.bin]"
proc saci_tx {w first} {
	while {[expr {[cc27xx.dap apreg 2 4] & 1}]} {}
	if {$first ne ""} { cc27xx.dap apreg 2 4 $first }
	cc27xx.dap apreg 2 0 $w
}
echo "enter SACI: [cc23xx saci_verify $A 0x800]"
set seq 0x90
saci_tx [expr {0x0E | ($seq << 8) | (16 << 16)}] 2
saci_tx 0xB7E3A08F 0
saci_tx $A ""
foreach w {0xF0F0F0F0 0xF0F0F0F0 0xF0F0F0F0 0xF0F0F0F0} { saci_tx $w "" }
while {[expr {[cc27xx.dap apreg 2 4] & 1}]} {}
set t [ms]; while {!([cc27xx.dap apreg 2 0xc] & 1)} { if {[ms]-$t > 5000} { echo "no SACI answer"; break } }
set h [cc27xx.dap apreg 2 8]
echo "run $N PROG_MAIN_SECTOR header [format 0x%08x $h] result [format 0x%02x [expr {($h >> 16) & 0xff}]] ms [expr {[ms]-$t}]"
reset halt
flash read_bank 0 $R/p$N-after.bin $A 0x800
echo "run $N after program: first16=[hex16 $R/p$N-after.bin] rest_blank=[expr {[string length [string map [list [binary format c -1] {}] [string range [read [open $R/p$N-after.bin rb]] 16 end]]] == 0}]"
flash erase_sector 0 461 461
flash read_bank 0 $R/p$N-end.bin $A 0x800
echo "run $N after erase: blank=[allff $R/p$N-end.bin]"
shutdown
