s = "hello"
puts s + " world"
puts s * 3
puts s.length
puts s.size
puts s.upcase
puts "ABC".downcase
puts s.capitalize
puts s.reverse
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
puts "abc".succ
puts "abc" <=> "abd"
puts "abc" == "abc"
puts "abc".eql?("abc")
puts "abc".equal?("abc")
puts "12abc".to_i
puts "abc".to_sym.inspect
puts "abc".to_s
puts "a-b-c".tr("-", "+")
puts "hello world".sub("o", "0")
puts "hello world".gsub("o", "0")
puts "%d items" % 5
puts "%05.1f|%s|%x" % [3.14159, "hi", 255]
puts "name: #{s}, size: #{s.size}"
t = "abc"
t << "def"
puts t
t.concat("!")
puts t
puts "abc".chars.inspect
puts "abc".bytes.inspect
puts "abc".each_char.to_a.inspect
puts "line1\nline2".lines.inspect
puts "abc".ord rescue puts "no ord"
puts 97.chr
puts "abc".freeze.frozen?
puts "Hello".swapcase
puts "hello"[10].inspect
puts "hello".count("l")
puts "hello".delete("l")
puts "hello".squeeze
puts "%s and %s" % ["a", "b"]
puts "abc".center(9, "*")
puts "abc".empty?
puts "".empty?
puts "a".."e"
puts ("a".."e").to_a.inspect
