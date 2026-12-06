class Animal
  attr_reader :name
  attr_accessor :age
  LEGS = 4
  def initialize(name, age = 1)
    @name = name
    @age = age
    $count = ($count || 0) + 1
  end
  def self.count
    $count
  end
  def speak
    "..."
  end
  def to_s
    "Animal(#{@name}, #{@age})"
  end
  def <=>(o)
    age <=> o.age
  end
  def ==(o)
    o.is_a?(Animal) && name == o.name
  end
  def birthday!
    @age += 1
    self
  end
  def legs
    LEGS
  end
end
class Dog < Animal
  def initialize(name)
    super(name, 3)
    @tricks = []
  end
  def speak
    "Woof"
  end
  def learn(t)
    @tricks << t
    self
  end
  def tricks
    @tricks
  end
  def describe
    super_s = to_s
    super_s + " " + speak
  end
end
module Walker
  def walk
    "#{name} walks"
  end
end
class Cat < Animal
  include Walker
  def speak
    "Meow"
  end
end
a = Animal.new("generic")
d = Dog.new("Rex")
c = Cat.new("Tom", 5)
puts a.to_s
puts d.to_s
puts c.to_s
puts a.speak
puts d.speak
puts c.speak
puts d.describe
puts c.walk
puts Animal.count
puts d.age
d.age = 10
puts d.age
puts d.birthday!.age
puts d.learn("sit").learn("roll").tricks.inspect
puts d.is_a?(Animal)
puts d.is_a?(Dog)
puts d.is_a?(Cat)
puts d.kind_of?(Walker)
puts c.is_a?(Walker)
puts d.instance_of?(Animal)
puts Dog.superclass
puts Dog.ancestors.inspect rescue puts "no ancestors"
puts d.respond_to?(:speak)
puts d.respond_to?(:fly)
puts d.class
puts d.legs
puts Animal::LEGS
puts a == Animal.new("generic")
puts a.instance_variables.inspect rescue puts "no instance_variables"
puts d.instance_variable_get(:@name) rescue puts "no ivar get"
puts [c, d, a].min_by { |x| x.age }.name
puts d.frozen?
puts d.nil?
puts nil.to_a.inspect
puts nil.to_s.inspect
puts nil.inspect
puts d.send(:speak)
puts d.public_send(:speak) rescue puts "no public_send"
class Animal
  def extra
    "reopened"
  end
end
puts d.extra
class Point
  attr_reader :x, :y
  def initialize(x, y); @x = x; @y = y; end
  def +(o); Point.new(@x + o.x, @y + o.y); end
  def -@; Point.new(-@x, -@y); end
  def [](i); i == 0 ? @x : @y; end
  def to_s; "(#{@x}, #{@y})"; end
  def inspect; "#<Point #{@x},#{@y}>"; end
end
p1 = Point.new(1, 2) + Point.new(3, 4)
puts p1.to_s
puts((-p1).to_s)
puts p1[1]
puts p1.inspect
class Ghost
  def method_missing(n, *args)
    "ghost #{n} #{args.inspect}"
  end
end
puts Ghost.new.boo(1, 2)

class WithClassVar
  @@n = 5
  def self.n
    @@n
  end
end
puts WithClassVar.n
