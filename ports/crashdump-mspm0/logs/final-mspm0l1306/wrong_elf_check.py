import re,subprocess,sys,os
L,good,bad=sys.argv[1:4]
dec=os.path.join(os.path.dirname(L),"..","..","host","crashdump_decode.py")
dec=os.path.abspath("host/crashdump_decode.py")
fs=["1","2","3","4","5","6"]
ok_dec=0; refused=0; n=0; leaks=0
for run in (1,2,3):
    txt=open(f"{L}/faults-default-run{run}.txt").read()
    blocks=[b for b in txt.split("\n--\n") if "CD1:" in b]
    for f,b in zip(fs,blocks):
        line=re.search(r"CD1:[0-9a-f]+",b).group(0); n+=1
        g=subprocess.run([sys.executable,dec,"--elf",good,line],capture_output=True,text=True)
        w=subprocess.run([sys.executable,dec,"--elf",bad,line],capture_output=True,text=True)
        open(f"{L}/decode/run{run}-fault{f}-right-elf.txt","w").write(f"exit {g.returncode}\n"+g.stdout+g.stderr)
        open(f"{L}/decode/run{run}-fault{f}-wrong-elf.txt","w").write(f"exit {w.returncode}\n"+w.stdout+w.stderr)
        ok_dec+= g.returncode==0
        refused+= w.returncode==3
        if re.search(r"\bmain\b|fault_|crashdump_",w.stdout): leaks+=1
        print(f"run {run} fault {f}: right-ELF exit {g.returncode}, wrong-ELF exit {w.returncode}")
print(f"right-ELF decoded {ok_dec} of {n}; wrong-ELF refused {refused} of {n}; wrong-ELF outputs with function names {leaks}")
