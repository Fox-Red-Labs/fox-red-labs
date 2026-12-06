# L5
puts a.equal?(:abc)
# L6
puts :abc.object_id == :abc.object_id
# L11
puts :abc.length
# L18
puts [1, 2, 3].map(&:to_s).inspect
# L19
puts [1, 2, 3].inject(:+)
# L20
puts :a.respond_to?(:to_s)
