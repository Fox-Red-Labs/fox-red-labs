# Two tasks adding to one global counter under a Mutex; each holds the lock across a 3 ms sleep, so the other task has to wait.
# Without the lock, updates would be lost. Task A makes the lock and the counter; B (t11_mutex_b.rb) waits 5 ms, then starts too.
$m = Mutex.new
$count = 0
$done = 0
20.times do
  $m.lock
  c = $count
  sleep_ms(3)
  $count = c + 1
  $m.unlock
end
$done += 1
sleep_ms(10) until $done == 2
puts "count=" + $count.to_s
