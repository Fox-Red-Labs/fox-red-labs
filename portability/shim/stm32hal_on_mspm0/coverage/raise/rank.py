import json,sys,collections,re
d=json.load(open(sys.argv[1]))
fails=[r for r in d["files"] if not r["ok"]]
print(len(fails),"fail")
# per failing file: set of blocking keys: symbols (st) + link_missing
def keys(r):
    ks=set()
    for k,n in r["symbols"]:
        if k=="header" and n in r["ext_headers"]: continue
        if k=="other": ks.add(("other",n[:70])); continue
        ks.add((k,n))
    for s in r.get("link_missing",[]): ks.add(("link",s))
    return ks
K={r["file"]:keys(r) for r in fails}
rem=dict(K)
n=0
while rem:
    c=collections.Counter(k for ks in rem.values() for k in ks)
    if not c: break
    (k,v),=c.most_common(1)
    freed=[f for f,ks in rem.items() if ks<= {k}] 
    # greedy by group: count files that contain k
    cnt=sum(1 for ks in rem.values() if k in ks)
    print(f"{k} files={cnt} alone-now={len(freed)}")
    rem={f:ks-{k} for f,ks in rem.items() if ks-{k}}
    n+=1
    if n>70: break
print("remaining",len(rem))
