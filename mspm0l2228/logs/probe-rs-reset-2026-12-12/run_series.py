import subprocess, sys, time, os
E=sys.argv[1]; PR=sys.argv[2]; IMG=sys.argv[3]; OCD=os.path.expanduser("~/xpack-openocd-0.12.0-7/bin/openocd")
PROBE="0451:bef3:" + os.environ["FRL_PROBE"]
def run(name, cmd, to=60):
    t=time.time()
    try:
        r=subprocess.run(cmd,capture_output=True,text=True,timeout=to); rc=r.returncode; out=r.stdout+r.stderr
    except subprocess.TimeoutExpired as e:
        rc=-999; out=(e.stdout or b"").decode(errors="replace")+(e.stderr or b"").decode(errors="replace")+"\nTIMEOUT"
    dt=time.time()-t
    open(f"{E}/{name}.txt","w").write("$ "+" ".join(cmd).replace(os.path.expanduser("~"),"~")+"\n"+out+f"\nexit={rc} seconds={dt:.2f}\n")
    print(f"{name}: exit={rc} {dt:.2f}s | "+(out.strip().splitlines()[-1][:150] if out.strip() else ""))
    return rc
base=[PR]
def ocd(name):
    return run(name,[OCD,"-f","interface/xds110.cfg","-c","adapter serial " + os.environ["FRL_PROBE"],"-c","transport select swd","-f","target/ti_mspm0.cfg","-c","init","-c","halt","-c","reg pc","-c","mdw 0x0 2","-c","resume","-c","shutdown"],40)
for n in (1,2,3):
    run(f"run{n}-1-reset-before",[PR,"reset","--chip","MSPM0L2228","--protocol","swd","--probe",PROBE])
    d=run(f"run{n}-2-download",[PR,"download","--chip","MSPM0L2228","--protocol","swd","--probe",PROBE,"--verify",IMG])
    run(f"run{n}-3-reset-after",[PR,"reset","--chip","MSPM0L2228","--protocol","swd","--probe",PROBE])
    run(f"run{n}-4-reset-again",[PR,"reset","--chip","MSPM0L2228","--protocol","swd","--probe",PROBE])
    if ocd(f"run{n}-5-openocd-check")!=0:
        print("STOP: OpenOCD could not reach the board; stop rule"); sys.exit(3)
