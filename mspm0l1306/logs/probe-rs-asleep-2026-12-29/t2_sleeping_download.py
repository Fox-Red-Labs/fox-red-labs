for i in (1, 2, 3):
    flash(SLEEP)
    for tool in ("0.32.0", "master"):
        say(f"-- sleeping run {i} {tool} download"); settle(); rc, _ = pr(tool, "download", "--verify", BLINK)
    say("-- after master download, before reset"); dout("master")
    pr("master", "reset"); say("-- after reset"); dout("master")
