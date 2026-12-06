import os
HERE=os.path.dirname(os.path.abspath(__file__))
import copy, numpy as np
np.seterr(all="ignore")
from sklearn.datasets import load_digits
from sklearn.model_selection import train_test_split
from sklearn.ensemble import RandomForestClassifier
import emlearn
np.seterr(all="ignore")
P=lambda *a: print(*a, flush=True)
d=load_digits(); X=d.data.astype(np.float32); y=d.target
Xtr,Xte,ytr,yte=train_test_split(X,y,test_size=0.25,random_state=42,stratify=y)
_,idx_te=train_test_split(np.arange(len(X)),test_size=0.25,random_state=42,stratify=y)
rf0=RandomForestClassifier(n_estimators=10,max_depth=None,random_state=1).fit(Xtr,ytr)
p0=rf0.predict(X)
rfi=copy.deepcopy(rf0)
for e in rfi.estimators_:
    t=e.tree_; s=t.children_left>=0
    t.threshold[s]=np.floor(t.threshold[s])+1     # x <= t  <=>  x < floor(t)+1 for whole-number x
P("== POINT 5: integer conversion, threshold floor(t)+1 written as 'x < k'")
P("thresholds all integer-valued after change:", bool(all((e.tree_.threshold[e.tree_.children_left>=0]==np.floor(e.tree_.threshold[e.tree_.children_left>=0])).all() for e in rfi.estimators_)))
P("range of new thresholds: %d..%d (int16 ok)"%(min(e.tree_.threshold[e.tree_.children_left>=0].min() for e in rfi.estimators_),max(e.tree_.threshold[e.tree_.children_left>=0].max() for e in rfi.estimators_)))
for tag,method in (("int16 inline","inline"),("int16 loadable","loadable")):
    cr=emlearn.convert(rfi,method=method,dtype="int16_t")
    em=np.array(cr.predict(X))
    dis=np.nonzero(em!=p0)[0]
    P("%s: vs UNshifted scikit-learn predict, all 1797 differ %d, test 450 differ %d"%(tag,len(dis),int(np.isin(dis,idx_te).sum())))
    if method=="inline":
        import tempfile; hdr=os.path.join(tempfile.mkdtemp(),"rf_int16.h"); cr.save(file=hdr,name="rf_int16",inference=["inline"])
# per-tree class agreement too: modified forest vs unshifted sklearn on proba
P("\n== extra: shipped approach (float, +0.001) on all 1797 vs UNshifted scikit-learn")
rfs=copy.deepcopy(rf0)
for e in rfs.estimators_:
    t=e.tree_; s=t.children_left>=0; t.threshold[s]+=0.001
cs=emlearn.convert(rfs,method="inline",dtype="float"); em=np.array(cs.predict(X))
P("emlearn C (float, +0.001) vs unshifted sklearn: all 1797 differ %d ; test 450 differ %d"%(int((em!=p0).sum()),int((em[idx_te]!=p0[idx_te]).sum())))
# compare generated source of int16 route with an exhaustive single-node check
import re
src=open(hdr).read()
cs_=[int(m) for m in re.findall(r"< (-?\d+)\)",src)]
P("int16 header thresholds: %d, min %d max %d"%(len(cs_),min(cs_),max(cs_)))
