sleep_ms(5)
20.times do
  $m.lock
  c = $count
  sleep_ms(3)
  $count = c + 1
  $m.unlock
end
$done += 1
