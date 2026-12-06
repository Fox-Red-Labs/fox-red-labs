s = "hello"
puts s + " world"
puts s * 3
puts s.length
puts s.size
puts s.upcase
puts "ABC".downcase
puts s[1]
puts s[1, 3]
puts s[1..2]
puts s[-1]
puts s.index("l")
puts s.include?("ell")
puts s.start_with?("he")
puts s.end_with?("lo")
puts "a,b,c".split(",").inspect
puts "a b  c".split(" ").inspect
puts "  pad ".strip + "|"
puts "x".ljust(3) + "|"
puts "x".rjust(3) + "|"
puts "abc" <=> "abd"
puts "abc" == "abc"
puts "12abc".to_i
puts "abc".to_sym.inspect
puts "abc".to_s
puts "a-b-c".tr("-", "+")
puts "name: #{s}, size: #{s.size}"
t = "abc"
t << "def"
puts t
puts t
puts "abc".bytes.inspect
puts "abc".ord rescue puts "no ord"
puts 97.chr
puts "hello"[10].inspect
puts "abc".empty?
puts "".empty?
puts "a".."e"
