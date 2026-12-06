puts 1 + 2
puts 7 * 6 - 2
puts 100 / 7
puts 100 % 7
puts -7 / 2
puts -7 % 3
puts 7 % -3
puts 2 ** 10
puts 1 << 10
puts 1024 >> 3
puts 0xFF & 0x0F
puts 5 | 2
puts 7 ^ 2
puts ~5
puts -5.abs
puts 10.to_s
puts 255.to_s(2)
puts 255.to_s(16)
puts "42".to_i
puts 3 <=> 5
puts 5 <=> 5
puts 3 == 3.0
puts 1_000_000 * 2000
puts 2147483647
puts 12345678 * 100
sum = 0
10.times { |i| sum += i }
puts sum
1.upto(3) { |i| puts i * i }
3.downto(1) { |i| puts i }
puts 10.clamp(1, 5)
puts Integer === 3
puts 3.class
puts 3.is_a?(Integer)
