# L23
puts a.sum
# L24
puts a.inject(0) { |s, x| s + x }
# L25
puts a.reduce(:+)
# L28
puts (a * 2).inspect
# L30
puts [[1, 2], [3, [4, 5]]].flatten.inspect
# L31
puts [1, 2, 3].zip([4, 5, 6]).inspect
# L32
puts [1, 2, 3, 4].each_slice(2).to_a.inspect
# L33
puts [1, 2, 3].each_with_index.map { |x, i| x * i }.inspect
# L35
puts [1, 2, 3].take(2).inspect
# L36
puts [1, 2, 3].drop(1).inspect
# L37
puts [3, 1, 2].sort_by { |x| -x }.inspect
# L40
puts [1, nil, 2, nil].compact.inspect
# L50
b.delete(20)
# L52
b.insert(1, 99)
# L58
puts [1, 2, 3].find { |x| x > 1 }
# L59
puts [1, 2, 3].partition { |x| x > 1 }.inspect
# L60
puts [1, 2, 3].min_by { |x| -x }
# L61
puts [[1, :a], [2, :b]].to_h.inspect
# L64
puts [1, 2, 3].each_cons(2).to_a.inspect
# L65
puts [1, 2, 3].rotate.inspect
# L66
puts [1, 2, 3].sample.class
# L68
puts [1, 2, 3].reverse_each.to_a.inspect
