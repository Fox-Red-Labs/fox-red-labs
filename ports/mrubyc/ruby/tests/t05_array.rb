a = [3, 1, 2]
puts a.inspect
a.push(9)
a << 7
puts a.inspect
puts a.pop
puts a.shift
a.unshift(0)
puts a.inspect
puts a.size
puts a.first
puts a.last
puts a.reverse.inspect
puts a.sort.inspect
puts a.sort { |x, y| y <=> x }.inspect
puts a.map { |x| x * 2 }.inspect
puts a.select { |x| x > 1 }.inspect
puts a.reject { |x| x > 1 }.inspect
puts a.include?(2)
puts a.index(2)
puts a.min
puts a.max
puts a.join("-")
puts (a + [5, 6]).inspect
puts ([1, 2, 2, 3, 3, 3].uniq).inspect
[10, 20].each_with_index { |x, i| puts "#{i}: #{x}" }
puts [1, 2, 3].count
puts [1, 2, 3, 4].count { |x| x.even? }
puts [1, 2, 3].empty?
puts [].empty?
puts Array.new(3, 0).inspect
puts Array.new(3) { |i| i * i }.inspect
b = [1, 2, 3, 4, 5]
puts b[1..3].inspect
puts b[-2, 2].inspect
b[1] = 20
puts b.inspect
puts b.inspect
puts b.inspect
puts b.delete_at(0)
puts b.inspect
puts [1, 2, 3].all? { |x| x > 0 }
puts [1, 2, 3].any? { |x| x > 2 }
puts [1, 2] <=> [1, 3]
puts [1, 2] == [1, 2]
puts [4, 5].first(1).inspect
puts ([1, 2, 3] & [2, 3, 4]).inspect
puts ([1, 2] | [2, 3]).inspect
puts ([1, 2, 3] - [2]).inspect
