h = { "a" => 1, "b" => 2 }
h["c"] = 3
puts h.inspect
puts h.size
puts h["a"]
puts h["z"].inspect
puts h.fetch("a")
puts h.fetch("z", 0)
puts h.has_key?("z")
puts h.keys.inspect
puts h.values.inspect
puts h.delete("a")
puts h.inspect
h.each { |k, v| puts "#{k}=#{v}" }
puts h.map { |k, v| v * 10 }.inspect
puts h.merge({ "d" => 4 }).inspect
puts h.count
puts h.empty?
puts({}.empty?)
d = Hash.new(0)
puts d.inspect
puts d["z"]
x = { a: 1, "b" => 2, 3 => [4, 5], nil => :n }
puts x.inspect
puts x[3].inspect
puts x[nil].inspect
puts h.key(3)
puts h.dup.inspect
h.clear
puts h.inspect
e = { 1 => 2 }
puts e.inspect
