flash(SLEEP)
for i in (1, 2, 3):
    for tool in ("0.32.0", "master"):
        for op, args in (("read", ("b32", "0x0", "4")), ("reset", ())):
            say(f"-- sleeping run {i} {tool} {op}"); settle(); pr(tool, op, *args)
    if i == 1:
        say("-- control: 0.32.0 read straight after a master session, no nRESET, 15 s later"); time.sleep(15); pr("0.32.0", "read", "b32", "0x0", "4")
    say(f"-- sleeping run {i} master still running after its reset"); settle(); dout("master")
