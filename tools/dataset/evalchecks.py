"""Checks an evaluation must pass before its number means anything (review 2026-10-09, Prompt 7). Pure Python so the
fixtures in tools/tests/test_eval_occupancy.py run on a stock python3; eval_occupancy.py calls the same functions.

A metric is only as good as its split: windows cut from the same minutes as the training data are near duplicates,
and a test set that shares a recording block, session, day or room with training measures memory, not skill.
"""


def overlap(train_groups, test_groups):
    """Group ids (blocks, days, sessions, rooms) present in both train and test. Must be empty."""
    return sorted(set(train_groups) & set(test_groups))


def check_groups(train_groups, test_groups):
    bad = overlap(train_groups, test_groups)
    if bad:
        raise ValueError(f"train and test share {len(bad)} group(s): {bad[:5]}{' ...' if len(bad) > 5 else ''}; "
                         "a window from a block or day that also trained the model is not held out")
    if not test_groups:
        raise ValueError("the test split is empty")


def check_preprocessing(model_input_shape, channels_expected, channels_used, window_expected, window_used):
    """The windows must be the shape and channel order the model was exported for; a silent mismatch gives a number
    about the wrong input."""
    if list(channels_used) != list(channels_expected):
        raise ValueError(f"channel order {list(channels_used)} differs from the model's {list(channels_expected)}")
    if window_used != window_expected:
        raise ValueError(f"window of {window_used} samples differs from the model's {window_expected}")
    dims = [d for d in model_input_shape if isinstance(d, int)]
    want = [len(channels_expected), window_expected]
    if dims[-3:-1] != want and dims[-2:] != want:
        raise ValueError(f"model input shape {model_input_shape} does not hold {len(channels_expected)} channels by {window_expected} samples")


def check_labels(labels, classes):
    """Every window has a label from the class list; nothing missing, nothing outside it."""
    missing = sum(1 for y in labels if y is None or (isinstance(y, float) and y != y))
    if missing:
        raise ValueError(f"{missing} window(s) have no label")
    bad = sorted({y for y in labels if y is not None and y == y and y not in classes})
    if bad:
        raise ValueError(f"labels outside the class list {sorted(classes)}: {bad}")
    present = sorted({y for y in labels})
    return present


def metrics(y_true, y_pred, classes):
    """accuracy, balanced accuracy (mean recall over classes present in the test set), per-class recall, confusion."""
    classes = list(classes)
    idx = {c: i for i, c in enumerate(classes)}
    cm = [[0] * len(classes) for _ in classes]
    for t, p in zip(y_true, y_pred):
        cm[idx[t]][idx[p]] += 1
    n = len(y_true)
    acc = sum(cm[i][i] for i in range(len(classes))) / n if n else float("nan")
    recall = {c: (cm[i][i] / sum(cm[i])) for c, i in idx.items() if sum(cm[i])}
    bal = sum(recall.values()) / len(recall) if recall else float("nan")
    return {"n": n, "accuracy": acc, "balanced_accuracy": bal, "recall": recall, "confusion": cm, "classes": classes,
            "definitions": {"accuracy": "windows whose predicted class equals the true class, over all test windows",
                            "balanced_accuracy": "mean of the per-class recalls over the classes present in the test set",
                            "recall": "per class, test windows of that class predicted as that class over all test windows of that class",
                            "confusion": "rows true class, columns predicted class, in the order of classes"}}
