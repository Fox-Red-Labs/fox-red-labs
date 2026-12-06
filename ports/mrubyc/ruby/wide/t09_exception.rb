begin
  1 / 0
rescue ZeroDivisionError => e
  puts "rescued " + e.message
end
begin
  raise "plain"
rescue => e
  puts e.class
  puts e.message
end
begin
  raise ArgumentError, "bad arg"
rescue ArgumentError => e
  puts e.message
end
class MyError < StandardError
  def initialize(msg = "my default")
    super
  end
end
begin
  raise MyError
rescue MyError => e
  puts e.message
end
begin
  raise MyError, "custom"
rescue StandardError => e
  puts e.class.to_s + ":" + e.message
end
def risky(n)
  raise TypeError, "neg" if n < 0
  n * 2
ensure
  puts "ensure #{n}"
end
puts risky(2)
begin
  risky(-1)
rescue TypeError => e
  puts "got " + e.message
end
tries = 0
begin
  tries += 1
  raise "again" if tries < 3
  puts "ok after #{tries}"
rescue
  retry
end
x = begin
  Integer("zz")
rescue ArgumentError
  -1
end
puts (raise "a" rescue "inline")
begin
  nil.foo
rescue NoMethodError => e
  puts "NoMethodError"
end
begin
  [1, 2].fetch(10)
rescue IndexError => e
  puts "IndexError"
end
begin
  {a: 1}.fetch(:b)
rescue KeyError => e
  puts "KeyError"
end
begin
  raise Exception, "base"
rescue Exception => e
  puts e.message
end
def nested
  begin
    raise "inner"
  rescue => e
    raise RuntimeError, "outer from " + e.message
  end
end
begin
  nested
rescue => e
  puts e.message
end
begin
  begin
    raise "one"
  ensure
    puts "inner ensure"
  end
rescue => e
  puts "outer " + e.message
end
r = [1, 2, 3].each do |i|
  begin
    raise "skip" if i == 2
    puts i
  rescue
    puts "rescued #{i}"
  end
end
catch_result = begin
  1
rescue
  2
else
  3
ensure
  4
end
puts catch_result
begin
  raise "to_s test"
rescue => e
  puts e.message
end
puts StandardError.new("m").message
puts (RuntimeError.new("r").is_a?(StandardError))
begin
  Float("x")
rescue => e
  puts e.class
end
begin
  :sym.unknown_method
rescue NoMethodError => e
  puts e.message
end
begin
  foo_undefined
rescue NameError => e
  puts e.class
end
