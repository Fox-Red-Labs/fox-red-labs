h = { "a" => 1, "b" => 2 }
h["c"] = 3
puts h.inspect
puts h.size
puts h["a"]
puts h["z"].inspect
puts h.fetch("a")
puts h.fetch("z", 0)
puts h.key?("b")
puts h.has_key?("z")
puts h.keys.inspect
puts h.values.inspect
puts h.delete("a")
puts h.inspect
h.each { |k, v| puts "#{k}=#{v}" }
h.each_pair { |k, v| puts "#{k}:#{v}" }
puts h.map { |k, v| v * 10 }.inspect
puts h.select { |k, v| v > 2 }.inspect
puts h.to_a.inspect
puts h.merge({ "d" => 4 }).inspect
puts h.min_by { |k, v| v }.inspect
puts h.sum { |k, v| v }
puts h.count
puts h.any? { |k, v| v > 2 }
puts h.empty?
puts({}.empty?)
d = Hash.new(0)
"hello".each_char { |c| d[c] += 1 }
puts d.inspect
puts d["z"]
puts h.sort_by { |k, v| -v }.inspect
puts h.invert.inspect
puts h.find { |k, v| v == 3 }.inspect
x = { a: 1, "b" => 2, 3 => [4, 5], nil => :n }
puts x.inspect
puts x[3].inspect
puts x[nil].inspect
puts h.key(3)
puts h.values_at("b", "c").inspect
puts h.dup.inspect
h.clear
puts h.inspect
e = { 1 => 2 }
e.store(5, 6)
puts e.inspect
puts e.each_with_object([]) { |(k, v), a| a << k + v }.inspect
puts e.reject { |k, v| k == 1 }.inspect
puts e.transform_values { |v| v + 1 }.inspect
puts e.to_a.flatten.inspect
