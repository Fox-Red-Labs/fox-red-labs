a = :abc
puts a.inspect
puts a.to_s
puts a == :abc
puts a.equal?(:abc)
puts :abc.object_id == :abc.object_id
puts :a.class
puts "abc".to_sym == :abc
puts a.to_proc.call("x") rescue puts "err"
puts [:b, :a, :c].sort.inspect
puts :abc.length
puts :abc <=> :abd
h = { a: 1, b: 2 }
puts h[:a]
puts h.keys.inspect
puts %i[x y z].inspect
puts :"with space".inspect
puts [1, 2, 3].map(&:to_s).inspect
puts [1, 2, 3].inject(:+)
puts :a.respond_to?(:to_s)
puts :abc.to_sym.inspect
puts :Abc.inspect
puts :abc?.inspect
puts :+.inspect
