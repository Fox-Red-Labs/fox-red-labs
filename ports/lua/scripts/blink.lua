-- Walk the RGB LED through red, green, blue, three times (about 4.5 s). Stop early with Ctrl-C when run from the prompt.
for round = 1, 3 do
  for _, c in ipairs({"red", "green", "blue"}) do
    board.led(c, true); board.sleep(500); board.led(c, false)
  end
end
print("blink done")
