# L9
puts h.key?("b")
# L16
h.each_pair { |k, v| puts "#{k}:#{v}" }
# L18
puts h.select { |k, v| v > 2 }.inspect
# L19
puts h.to_a.inspect
# L21
puts h.min_by { |k, v| v }.inspect
# L22
puts h.sum { |k, v| v }
# L24
puts h.any? { |k, v| v > 2 }
# L28
"hello".each_char { |c| d[c] += 1 }
# L31
puts h.sort_by { |k, v| -v }.inspect
# L32
puts h.invert.inspect
# L33
puts h.find { |k, v| v == 3 }.inspect
# L39
puts h.values_at("b", "c").inspect
# L44
e.store(5, 6)
# L46
puts e.each_with_object([]) { |(k, v), a| a << k + v }.inspect
# L47
puts e.reject { |k, v| k == 1 }.inspect
# L48
puts e.transform_values { |v| v + 1 }.inspect
# L49
puts e.to_a.flatten.inspect
