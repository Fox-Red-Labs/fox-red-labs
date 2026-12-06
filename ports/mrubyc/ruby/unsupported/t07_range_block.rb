# L1
puts (1..5).to_a.inspect
# L2
puts (1...5).to_a.inspect
# L3
puts (1..10).step(3).to_a.inspect
# L4
puts (1..5).include?(3)
# L5
puts (1..5).sum
# L6
puts (1..5).map { |x| x * x }.inspect
# L7
puts (1..5).select(&:even?).inspect
# L8
puts (1..4).inject(:*)
# L11
puts (1..5).min
# L12
puts (1..5).max
# L13
puts (1..5).size
# L14
puts (1..3).each_with_index.to_a.inspect
# L16
('a'..'c').each { |c| puts c }
# L17
puts (1..5).cover?(5)
# L18
puts (1...5).cover?(5)
# L29
sq = ->(x) { x * x }
# L30
puts sq.call(7)
# L31
puts sq.(8)
# L32
puts sq[9]
# L33
add = proc { |a, b| (a || 0) + (b || 0) }
# L34
puts add.call(1, 2)
# L35
puts add.call(1)
# L37
inc = -> { counter += 1 }
# L38
3.times { inc.call }
# L44
c1 = make_counter
# L45
c2 = make_counter
# L46
puts c1.call
# L47
puts c1.call
# L48
puts c2.call
# L49
puts [1, 2, 3].map(&sq).inspect
# L50
puts [1, 2, 3].each_with_object([]) { |x, a| a << x * 2 }.inspect
# L69
puts (1..3).reduce(:+)
# L70
puts 5.times.map { |x| x }.inspect
# L71
puts (1..3).zip(4..6).inspect
# L81
puts (1..3).frozen?
