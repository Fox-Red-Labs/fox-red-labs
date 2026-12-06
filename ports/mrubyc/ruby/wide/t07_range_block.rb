puts (1..5).to_a.inspect
puts (1...5).to_a.inspect
puts (1..10).step(3).to_a.inspect
puts (1..5).include?(3)
puts (1..5).sum
puts (1..5).map { |x| x * x }.inspect
puts (1..5).select(&:even?).inspect
puts (1..4).inject(:*)
puts (1..5).first
puts (1..5).last
puts (1..5).min
puts (1..5).max
puts (1..5).size
puts (1..3).each_with_index.to_a.inspect
(1..3).each { |i| puts i }
('a'..'c').each { |c| puts c }
puts (1..5).cover?(5)
puts (1...5).cover?(5)
puts (1..Float::INFINITY).first(2).inspect rescue puts "no infinity"
def twice
  yield 1
  yield 2
end
twice { |x| puts x * 10 }
def with_block(&b)
  b.call(5)
end
puts with_block { |x| x + 1 }
sq = ->(x) { x * x }
puts sq.call(7)
puts sq.(8)
puts sq[9]
add = proc { |a, b| (a || 0) + (b || 0) }
puts add.call(1, 2)
puts add.call(1)
counter = 0
inc = -> { counter += 1 }
3.times { inc.call }
puts counter
def make_counter
  n = 0
  -> { n += 1 }
end
c1 = make_counter
c2 = make_counter
puts c1.call
puts c1.call
puts c2.call
puts [1, 2, 3].map(&sq).inspect
puts [1, 2, 3].each_with_object([]) { |x, a| a << x * 2 }.inspect
r = [1, 2, 3].each do |x|
  next if x == 2
  puts x
end
puts r.inspect
puts [1, 2, 3, 4].each { |x| break x * 10 if x == 3 }
i = 0
i += 1 while i < 10
puts i
j = 10
j -= 1 until j < 5
puts j
for k in 1..3 do puts k end
loop do
  i += 1
  break if i > 12
end
puts i
puts (1..3).reduce(:+)
puts 5.times.map { |x| x }.inspect
puts (1..3).zip(4..6).inspect
case 5
when 1..3 then puts "low"
when 4..6 then puts "mid"
else puts "high"
end
case "x"
when "a", "b" then puts "ab"
when String then puts "string"
end
puts (1..3).frozen?
