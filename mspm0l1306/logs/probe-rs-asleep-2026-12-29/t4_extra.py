flash(TICK)
for i in (1, 2, 3):
    say(f"-- no-reset check run {i}: wake counter (1 a second) at 0x20000000, TICK image"); settle(20)
    pr("master", "read", "b32", "0x20000000", "1"); time.sleep(10); pr("master", "read", "b32", "0x20000000", "1")
flash(SLEEP)
for i in (1, 2, 3):
    say(f"-- sleeping run {i} master read --connect-under-reset"); settle(); pr("master", "read", "b32", "0x0", "4", extra=("--connect-under-reset",))
for tool in ("0.32.0", "master"):
    say(f"-- RUST_LOG=debug, sleeping, {tool}"); settle(); pr(tool, "read", "b32", "0x0", "4", env={"RUST_LOG": "probe_rs=debug"})
flash(BLINK)
for i in (1, 2, 3):
    say(f"-- control run {i}: awake (gpio_toggle_output), 0.32.0 read, reset"); settle(2); pr("0.32.0", "read", "b32", "0x0", "4"); pr("0.32.0", "reset")
blank()
for i in (1, 2, 3):
    for w in (1, 15):
        say(f"-- control run {i}: blank, {w} s after nRESET, 0.32.0 read"); settle(w); pr("0.32.0", "read", "b32", "0x0", "4")
for tool in ("0.32.0", "master"):
    say(f"-- RUST_LOG=debug, blank, {tool}"); settle(); pr(tool, "read", "b32", "0x0", "4", env={"RUST_LOG": "probe_rs=debug"})
