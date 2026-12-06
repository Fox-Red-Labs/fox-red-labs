puts LED.set(1, true)
puts LED.pin(1)
puts LED.set(1, false)
puts LED.pin(1)
puts LED.set(2, true)
puts LED.pin(2)
puts LED.pin(1)
puts LED.set(2, false)
begin
  LED.set(3, true)
rescue ArgumentError => e
  puts "ArgumentError " + e.message
end
begin
  LED.pin(0)
rescue ArgumentError => e
  puts "ArgumentError " + e.message
end
puts LCD.show(1234)
puts LCD.show(0)
puts LCD.show(50)
puts LCD.show(999999)
puts LCD.show(7)
begin
  LCD.show(1000000)
rescue ArgumentError => e
  puts "ArgumentError " + e.message
end
begin
  LCD.show(-1)
rescue ArgumentError => e
  puts "ArgumentError " + e.message
end
begin
  LCD.show("x")
rescue ArgumentError => e
  puts "ArgumentError " + e.message
end
t0 = Board.millis
sleep_ms(500)
d = Board.millis - t0
puts d >= 497
puts "T:sleep500 " + d.to_s
puts Board.pool_used > 0
LCD.show(0)
