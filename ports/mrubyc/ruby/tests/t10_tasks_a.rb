# Two tasks, sleeping: A prints at 0, 200, 400 ms; B (t10_tasks_b.rb) at 100, 300, 500 ms. The lines must alternate A0 B0 A1 B1 A2 B2.
3.times do |i|
  puts "A" + i.to_s
  sleep_ms(200)
end
