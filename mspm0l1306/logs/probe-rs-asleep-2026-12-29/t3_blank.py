flash(BLINK); blank()
for i in (1, 2, 3):
    for tool in ("0.32.0", "master"):
        for op, args in (("read", ("b32", "0x0", "4")), ("reset", ())):
            say(f"-- blank run {i} {tool} {op}"); settle(); pr(tool, op, *args)
for i in (1, 2, 3):
    for tool in ("0.32.0", "master"):
        say(f"-- blank run {i} {tool} download"); settle(); rc, _ = pr(tool, "download", "--verify", BLINK)
    say("-- after master download, before reset"); dout("master")
    pr("master", "reset"); say("-- after reset"); dout("master")
    if i < 3: blank()
