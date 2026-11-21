-- Micro-benchmarks, timed inside Lua with board.cycles() (DWT cycle counter) and board.millis().
-- Output: BENCH <name> cycles=<n> ms=<n> result=<value>
local cycles, millis = board.cycles, board.millis
local function timeit(name, f)
  collectgarbage(); collectgarbage()
  local c0, m0 = cycles(), millis()
  local r = f()
  local c1, m1 = cycles(), millis()
  print(string.format("BENCH %s cycles=%d ms=%d result=%s", name, (c1 - c0) & 0xffffffff, m1 - m0, tostring(r)))
end

-- 1. fib(25), plain recursion: 242,785 calls
local function fib(n) if n < 2 then return n end return fib(n - 1) + fib(n - 2) end
timeit("fib25", function() return fib(25) end)

-- 2. the recursion uLisp's benchmark uses, (fib 23): 57,313 calls
local function fibu(n) if n < 3 then return 1 end return fibu(n - 1) + fibu(n - 2) end
timeit("fib23_ulisp_shape", function() return fibu(23) end)

-- 3. 100,000 loop passes, each inserting into a table; a fresh table every 1,000 inserts (the 100k-element array would not fit)
timeit("loop_insert_100k", function()
  local t, sum = {}, 0
  for i = 1, 100000 do
    table.insert(t, i)
    if #t == 1000 then sum = sum + #t; t = {} end
  end
  return sum
end)

-- 4. string building: 20,000 three-part concatenations, then table.concat of 500 pieces
timeit("string_concat", function()
  local s
  for i = 1, 20000 do s = "item" .. i .. ":" .. (i * 2) end
  local parts = {}
  for i = 1, 500 do parts[i] = "p" .. i end
  return #s + #table.concat(parts, ",")
end)

-- 5. float loop: 100,000 passes of one multiply, one add, one divide in Lua's 64-bit float
timeit("float_loop_100k", function()
  local x = 0.0
  for i = 1, 100000 do x = x + (i * 0.5) / (i + 1.5) end
  return string.format("%.6f", x)
end)

-- 6. float library calls: 20,000 sin and sqrt
timeit("float_math_20k", function()
  local x = 0.0
  for i = 1, 20000 do x = x + math.sin(i * 0.001) + math.sqrt(i) end
  return string.format("%.4f", x)
end)

-- 7. empty loop, 200,000 passes (compare with the MicroPython loop pass row)
timeit("empty_loop_200k", function() for i = 1, 200000 do end return 200000 end)

-- 8. a full collection with about 8 kB of live tables
timeit("gc_full", function()
  local keep = {}
  for i = 1, 200 do keep[i] = {i} end
  collectgarbage()
  return #keep
end)
-- 9. what the concatenation test spends on number-to-text: 20,000 tostring(i), then 20,000 concatenations of text only
timeit("tostring_20k", function() local s for i = 1, 20000 do s = tostring(i) end return s end)
timeit("concat_text_20k", function() local a, b, s = "item", "40000" for i = 1, 20000 do s = a .. b .. a end return #s end)

local _, used, total = board.heap()
print(string.format("BENCH heap_used=%d arena=%d count_kb=%.2f", used, total, collectgarbage("count")))
print("BENCH done")
