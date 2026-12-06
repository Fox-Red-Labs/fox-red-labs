# Runs once at every start, before the host protocol: proves the VM, the board classes and the console.
puts "boot: Ruby " + RUBY_VERSION + ", mruby/c " + MRUBYC_VERSION
LED.set(2, true)
LCD.show(1234)
puts "boot: millis=" + Board.millis.to_s
LED.set(2, false)
