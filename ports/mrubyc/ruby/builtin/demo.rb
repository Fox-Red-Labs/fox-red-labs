# Built-in program 1: the green LED toggles and the display counts, once a second, for ten seconds.
i = 0
while i < 10
  LCD.show(i)
  LED.set(2, i % 2 == 0)
  sleep_ms(1000)
  i += 1
end
puts "demo done"
