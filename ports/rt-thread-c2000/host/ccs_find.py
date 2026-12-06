"""Find CCStudio's scripting launcher (run.sh): FRL_CCS, then /Applications/ti, ~/ti, $FRL_TI_ROOT."""
import glob, os, sys

def ccs_run_sh():
    cands = []
    if os.environ.get("FRL_CCS"):
        cands.append(os.environ["FRL_CCS"])
    roots = ["/Applications/ti", os.path.expanduser("~/ti")] + ([os.environ["FRL_TI_ROOT"]] if os.environ.get("FRL_TI_ROOT") else [])
    for r in roots:
        cands += sorted(glob.glob(os.path.join(r, "ccs*", "ccs")), reverse=True)
    for c in cands:
        p = c if c.endswith("run.sh") else os.path.join(c, "scripting", "run.sh")
        if os.path.exists(p):
            return p
    sys.exit("CCStudio not found: set FRL_CCS to its 'ccs' folder (the one holding scripting/run.sh).")
