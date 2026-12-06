# L52
x = begin
  Integer("zz")
rescue ArgumentError
  -1
end
# L63
begin
  [1, 2].fetch(10)
rescue IndexError => e
  puts "IndexError"
end
# L68
begin
  {a: 1}.fetch(:b)
rescue KeyError => e
  puts "KeyError"
end
