# Write a main-flash image back through the cc23xx driver, then read it back. R = folder with orig.bin.
set R $::env(R)
proc ms {} { return [clock milliseconds] }
init
reset halt
flash probe 0
set t [ms]; flash write_image erase $R/orig.bin 0 bin; echo "TIME write_image_ms [expr {[ms]-$t}]"
set t [ms]; flash read_bank 0 $R/readback.bin 0 0xE8000; echo "TIME read_bank_ms [expr {[ms]-$t}]"
shutdown
