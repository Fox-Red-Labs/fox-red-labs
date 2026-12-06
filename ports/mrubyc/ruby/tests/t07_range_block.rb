puts (1..5).first
puts (1..5).last
(1..3).each { |i| puts i }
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
counter = 0
puts counter
def make_counter
  n = 0
  -> { n += 1 }
end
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
case 5
when 1..3 then puts "low"
when 4..6 then puts "mid"
else puts "high"
end
case "x"
when "a", "b" then puts "ab"
when String then puts "string"
end
