class Point
  def initialize(x); @x = x; end
  def inspect; "#<Point #{@x}>"; end
end
p1 = Point.new(1)
puts [p1].inspect
puts "after"
