# Fills the pool: every pass adds a 100-byte string to a global array.
$a = []
i = 0
loop do
  $a << ("x" * 100)
  i += 1
end
