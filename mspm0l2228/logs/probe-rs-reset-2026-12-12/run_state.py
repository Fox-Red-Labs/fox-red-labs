import subprocess, sys, time, os
E=sys.argv[1]; PR=sys.argv[2]; IMG=sys.argv[3]
PROBE="0451:bef3:" + os.environ["FRL_PROBE"]; C=["--chip","MSPM0L2228","--protocol","swd","--probe",PROBE]
def sh(cmd,to=60):
    try:
        r=subprocess.run(cmd,capture_output=True,text=True,timeout=to); return r.returncode,(r.stdout+r.stderr).strip()
    except subprocess.TimeoutExpired: return -999,"TIMEOUT"
def observe(tag,f):
    rc,o=sh([PR,"read"]+C+["b32","0xE000EDF0","1"]); f.write(f"{tag} DHCSR exit={rc} {o}\n")
    vals=[]
    for i in range(8):
        rc,o=sh([PR,"read"]+C+["b32","0x400A1280","1"]); rc2,o2=sh([PR,"read"]+C+["b32","0x400A3280","1"])
        vals.append((o,o2)); f.write(f"{tag} read{i} t={time.time():.2f} GPIOA_DOUT exit={rc} {o} | GPIOB_DOUT exit={rc2} {o2}\n"); time.sleep(0.15)
    d=len(set(vals)); f.write(f"{tag} distinct DOUT pairs in 8 reads: {d}\n"); return d
for n in (1,2,3):
    with open(f"{E}/state-run{n}.txt","w") as f:
        rc,o=sh([PR,"download"]+C+["--verify",IMG]); f.write(f"download exit={rc} {o.splitlines()[-1] if o else ''}\n")
        a=observe("after-download",f)
        rc,o=sh([PR,"reset"]+C); f.write(f"reset exit={rc} {o}\n")
        b=observe("after-reset",f)
        rc,o=sh([PR,"reset"]+C); f.write(f"reset2 exit={rc} {o}\n")
        c=observe("after-reset2",f)
    print(f"run{n}: distinct DOUT pairs after download={a} after reset={b} after second reset={c}")
