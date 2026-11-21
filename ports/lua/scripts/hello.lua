print("Hello from " .. _VERSION .. " on a Cortex-M33 at " .. board.cpu_hz() // 1000000 .. " MHz")
local free, used, total = board.heap()
print(string.format("heap: largest free block %d, Lua uses %d, arena %d bytes", free, used, total))
