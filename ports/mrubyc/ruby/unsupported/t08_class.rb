# L86
puts d.instance_of?(Animal)
# L87
puts Dog.superclass
# L89
puts d.respond_to?(:speak)
# L90
puts d.respond_to?(:fly)
# L97
puts [c, d, a].min_by { |x| x.age }.name
# L98
puts d.frozen?
# L103
puts d.send(:speak)
# L132
class WithClassVar
  @@n = 5
  def self.n
    @@n
  end
end
# L138
puts WithClassVar.n
