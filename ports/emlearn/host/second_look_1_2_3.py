import os
HERE=os.path.dirname(os.path.abspath(__file__))
import copy, json, sys, numpy as np
np.seterr(all="ignore")
from sklearn.datasets import load_digits
from sklearn.model_selection import train_test_split
from sklearn.ensemble import RandomForestClassifier
import emlearn, sklearn
np.seterr(all="ignore")
P=lambda *a: print(*a, flush=True)
d=load_digits(); X=d.data.astype(np.float32); y=d.target
Xtr,Xte,ytr,yte=train_test_split(X,y,test_size=0.25,random_state=42,stratify=y)
idx_all=np.arange(len(X)); _,idx_te=train_test_split(idx_all,test_size=0.25,random_state=42,stratify=y)
rf0=RandomForestClassifier(n_estimators=10,max_depth=None,random_state=1).fit(Xtr,ytr)   # unshifted trained model
rfs=copy.deepcopy(rf0)
for e in rfs.estimators_:
    t=e.tree_; s=t.children_left>=0; t.threshold[s]+=0.001
tz=np.load(os.path.join(HERE,"testset.npz"))
P("== POINT 1: what is the board compared with")
P("sklearn", sklearn.__version__, "emlearn", emlearn.__version__)
P("shipped testset pred_rf == shifted sklearn predict on test:", int((tz["pred_rf"]==rfs.predict(Xte)).sum()),"/450")
P("shipped testset pred_rf == UNshifted sklearn predict on test:", int((tz["pred_rf"]==rf0.predict(Xte)).sum()),"/450")
P("test set identical to rebuilt split:", bool((tz["X"]==Xte.astype(np.uint8)).all()))
p0=rf0.predict(X); ps=rfs.predict(X)
P("all 1797: shifted vs unshifted class differs:", int((p0!=ps).sum()), "; test 450:", int((p0[idx_te]!=ps[idx_te]).sum()))
P("accuracy unshifted all/test: %.4f %.4f ; shifted: %.4f %.4f"%((p0==y).mean(),(p0[idx_te]==y[idx_te]).mean(),(ps==y).mean(),(ps[idx_te]==y[idx_te]).mean()))
# per-tree leaf decisions
dl=0; dtree_img=0; dcls=0; tot=0
leaf0=np.stack([e.apply(X) for e in rf0.estimators_],1); leafs=np.stack([e.apply(X) for e in rfs.estimators_],1)
diff=leaf0!=leafs
P("per-tree leaf decisions (all 1797 x 10 trees = %d): differ %d ; images with >=1 differing tree %d"%(diff.size,diff.sum(),diff.any(1).sum()))
dt=diff[idx_te]; P("test 450 x 10 = %d: differ %d ; images with >=1 differing tree %d"%(dt.size,dt.sum(),dt.any(1).sum()))
# per-tree class differs
c0=np.stack([e.predict(X) for e in rf0.estimators_],1); cs=np.stack([e.predict(X) for e in rfs.estimators_],1)
P("per-tree class differs (all): %d of %d"%((c0!=cs).sum(), c0.size))
# probability change
pr0=rf0.predict_proba(X); prs=rfs.predict_proba(X)
P("max |proba change| all: %.4f ; images whose proba vector changed: %d"%(abs(pr0-prs).max(), int((abs(pr0-prs).sum(1)>1e-12).sum())))
P("each differing-leaf case is an input exactly equal to the old threshold (x==t) :")
bad=0;n=0
for k,(e0,es) in enumerate(zip(rf0.estimators_,rfs.estimators_)):
    t=e0.tree_
    path=e0.decision_path(X)
    for i in np.nonzero(diff[:,k])[0]:
        nodes=path[i].indices
        hit=any(t.children_left[nd]>=0 and X[i,t.feature[nd]]==t.threshold[nd] for nd in nodes)
        n+=1; bad+=(not hit)
P(" differing (image,tree) cases:",n," of which with an equality on the path:",n-bad)

P("\n== POINT 2: reproduce emlearn C vs unshifted sklearn")
def conv(rf,dtype,method="inline"):
    return emlearn.convert(rf,method=method,dtype=dtype)
for tag,dtype,method in (("int16 default (inline)","int16_t","inline"),("int16 loadable","int16_t","loadable"),("float inline","float","inline")):
    cr=conv(rf0,dtype,method)
    em=np.array(cr.predict(X)); 
    dis=np.nonzero(em!=p0)[0]
    P("%-24s unshifted sklearn vs emlearn C: all1797 differ %d ; test450 differ %d"%(tag,len(dis),int(np.isin(dis,idx_te).sum())))
    if tag=="int16 default (inline)": cr_int=cr
    if tag=="float inline": cr_f=cr; em_f=em; dis_f=dis
# why: examine per-node divergence for the float build
def trace_diff(rf, mode, imgs):
    """for each image find nodes on sklearn path where C rule (mode) goes other way"""
    reasons={}
    for k,e in enumerate(rf.estimators_):
        t=e.tree_
        for i in imgs:
            node=0
            while t.children_left[node]>=0:
                f=t.feature[node]; th=t.threshold[node]; x=float(X[i,f])
                sk = x<=th
                if mode=="float": c = np.float32(x) < np.float32(round(th,6))
                else: c = int(x) < int(th)
                if sk!=c:
                    key=("x==t whole" if x==th else "x==floor(t) < t (half threshold)" if x==int(th) and th!=x else "other")
                    reasons[key]=reasons.get(key,0)+1
                    break_=True
                node = t.children_left[node] if sk else t.children_right[node]
    return reasons
P("float C rule, first-divergence reasons on disagreeing images:", trace_diff(rf0,"float",dis_f))
dis_i=np.nonzero(np.array(cr_int.predict(X))!=p0)[0]
P("int16 C rule, divergence reasons on disagreeing images:", trace_diff(rf0,"int",dis_i))
ths=np.concatenate([e.tree_.threshold[e.tree_.children_left>=0] for e in rf0.estimators_])
whole=(ths==np.floor(ths)); half=(ths-np.floor(ths)==0.5)
P("thresholds: %d total, whole-number %d, x.5 %d, other %d; min %g max %g"%(len(ths),whole.sum(),half.sum(),(~whole&~half).sum(),ths.min(),ths.max()))
# show examples
cnt=0
for i in dis_f[:5]:
    P(" float-build disagreement image", i, "sklearn",p0[i],"C",em_f[i], "in test" if i in idx_te else "train")

P("\n== POINT 3: exhaustive threshold check, float32")
fails=[]
xs=np.arange(0,17,dtype=np.float32)
for sh in (0.001,):
  for th in np.unique(ths):
    cthr=np.float32(float("%.6f"%(th+sh)))   # what emlearn writes: "%.6f" then float literal
    for x in xs:
        if (x<cthr)!=(x<=np.float32(th) if False else (float(x)<=th)): fails.append((float(th),float(x)))
P("distinct thresholds checked:",len(np.unique(ths)),"x 17 values; failures:",len(fails), fails[:5])
# also the shifted model as actually converted: read written thresholds from generated header
import re
txt=open(os.path.join(HERE,"..","gen","rf_model.h")).read()
consts=[float(m) for m in re.findall(r"< (-?\d+\.\d+)f",txt)]
P("thresholds in shipped gen/rf_model.h:",len(consts),"; fractional parts distinct:",sorted(set(round(c-np.floor(c),6) for c in consts)))
# margin: gap to nearest integer or half neighbour
fr=sorted(set(round(c-np.floor(c),6) for c in consts))
P("shifted constant distance above its original threshold, float32 representation error max: %.3g"%max(abs(float(np.float32(c))-c) for c in consts))
P("largest distance between a whole-number threshold's float32 constant and the next integer above it is 1-0.001=0.999; the smallest gap below k+1 is",1-0.501)
# generic argument: any t with fractional part f in {0,.5}: need x<=t <=> x< t+.001 for integer x: smallest integer > t is floor(t)+1 >= t+0.5 > t+0.001
