#!/usr/bin/env python3
"""Train a random forest and a small MLP on scikit-learn's digits set (8x8 images, 1797 samples, 64 features of 0..16),
convert both with emlearn to inline C, and write the test set and the Python predictions for the board test.
Run in a venv:  venv/bin/python3 host/train.py  (writes gen/ and host/testset.npz)"""
import os, sys, json, numpy as np
from sklearn.datasets import load_digits
from sklearn.model_selection import train_test_split
from sklearn.ensemble import RandomForestClassifier
from sklearn.neural_network import MLPClassifier
import sklearn, emlearn
np.seterr(all="ignore")      # importing emlearn turns float underflow into an error; the optimiser and sklearn underflow harmlessly

here = os.path.dirname(os.path.abspath(__file__)); gen = os.path.join(here, "..", "gen"); os.makedirs(gen, exist_ok=True)
d = load_digits()
X = d.data.astype(np.float32); y = d.target
Xtr, Xte, ytr, yte = train_test_split(X, y, test_size=0.25, random_state=42, stratify=y)
SC = np.float32(1 / 16)          # the MLP sees features/16 (a power of two: exact in float32); the board does the same multiply

rf = RandomForestClassifier(n_estimators=10, max_depth=None, random_state=1).fit(Xtr, ytr)
mlp = MLPClassifier(hidden_layer_sizes=(24,), activation="relu", max_iter=600, random_state=1).fit(Xtr * SC, ytr)

# emlearn writes every split as "x < t", sklearn splits at "x <= t". The two differ only when an input equals t exactly, and t is the
# midpoint of two training values (often a whole number, which a test image can hit). Moving each threshold up by 0.001 makes the
# two rules identical for whole-number inputs; the forest is then the same for whole-number inputs, and the forest's own predictions are recomputed below.
untouched = RandomForestClassifier(n_estimators=10, max_depth=None, random_state=1).fit(Xtr, ytr)
cr0 = emlearn.convert(untouched, method="inline", dtype="float")
agree_untouched = float((np.array(cr0.predict(Xte)) == untouched.predict(Xte)).mean())
for e in rf.estimators_:
    t = e.tree_; split = t.children_left >= 0
    t.threshold[split] += 0.001
cr = emlearn.convert(rf, method="inline", dtype="float")   # the default int16 features turn "x <= 3.0" into "x < 3" and misclassify (see README)
cm = emlearn.convert(mlp, method="loadable")   # the "inline" generator of emlearn 0.23.2 fails on a string activation (see README)
cr.save(file=os.path.join(gen, "rf_model.h"), name="rf_model", inference=["inline"])
cm.save(file=os.path.join(gen, "mlp_model.h"), name="mlp_model", inference=["loadable"])

pr_rf = rf.predict(Xte); pr_mlp = mlp.predict(Xte * SC)
# what emlearn's own C code gives on the Mac, built by emlearn through the host compiler
em_rf = np.array(cr.predict(Xte)); em_mlp = np.array(cm.predict(Xte * SC))
np.savez(os.path.join(here, "testset.npz"), X=Xte.astype(np.uint8), y=yte, pred_rf=pr_rf, pred_mlp=pr_mlp, em_rf=em_rf, em_mlp=em_mlp)
info = dict(sklearn=sklearn.__version__, emlearn=emlearn.__version__, n_train=len(Xtr), n_test=len(Xte),
            acc_rf=float((pr_rf == yte).mean()), acc_mlp=float((pr_mlp == yte).mean()),
            mac_emlearn_vs_python_rf=float((em_rf == pr_rf).mean()), mac_emlearn_vs_python_rf_before_threshold_shift=agree_untouched, acc_rf_before_shift=float((untouched.predict(Xte)==yte).mean()), mac_emlearn_vs_python_mlp=float((em_mlp == pr_mlp).mean()),
            mlp_params=int(sum(w.size for w in mlp.coefs_) + sum(b.size for b in mlp.intercepts_)),
            rf_nodes=int(sum(e.tree_.node_count for e in rf.estimators_)))
print(json.dumps(info, indent=1)); json.dump(info, open(os.path.join(gen, "train-info.json"), "w"), indent=1)
