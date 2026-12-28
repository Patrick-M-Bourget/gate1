"""Validate offline style reports without NumPy, a DAW or licensed plugins."""

import csv
import math
import sys
from pathlib import Path


def require(ok, context):
    if not ok:
        raise ValueError(context)


def load(root, name, styles):
    rows = {}
    with (root / (name + ".csv")).open() as f:
        for item in csv.DictReader(f):
            require(item.pop("plugin") == name, name)
            key = (item.pop("style"), int(item.pop("rate")))
            row = {k: float(v) for k, v in item.items()}
            require(key not in rows and all(map(math.isfinite, row.values())), key)
            rows[key] = row
    require(set(rows) == {(s, r) for s in styles for r in (48000, 96000)}, name)
    return rows


def check(root, drums_only):
    before = load(root, "before", ["Classic"])
    ref = load(root, "pro-g", ["Classic", "Clean", "Vocal", "Guitar"])
    styles = ["Classic", "Drums"]
    if not drums_only:
        styles.extend(["Clean", "Vocal", "Guitar", "Bass"])
    now = load(root, "gate1", styles)
    for rate in (48000, 96000):
        base = before["Classic", rate]
        reference = ref["Classic", rate]
        require(base == now["Classic", rate], f"Classic drift at {rate}")
        d = now["Drums", rate]
        for k, limit in {
            "first": 4,
            "ahead": 0.1,
            "fast": 0.5,
            "max_step": 0.06,
        }.items():
            require(0 <= d[k] <= limit, (rate, k, d[k]))
        for k in ("depth", "bleed", "close50", "gap"):
            require(abs(d[k] - base[k]) < 0.02, (rate, k, d[k]))
        for k in ("drums_start", "retrigger"):
            require(d[k] < base[k], (rate, k, d[k]))
        for style in styles:
            row = now[style, rate]
            require(
                abs(row["bleed"] - 40) < 0.01 and abs(row["depth"] - 40) < 0.01,
                (style, "depth"),
            )
            require(
                max(abs(row[k]) for k in ("tone60", "tone120")) < 0.01, (style, "tone")
            )
        if not drums_only:
            for style in ("Clean", "Vocal", "Bass"):
                row = now[style, rate]
                require(
                    abs(row["tone30"]) < 0.01 and row["third_dbc"] < -100,
                    (style, "30 Hz"),
                )
            for style in ("Vocal", "Guitar"):
                k = style.lower() + "_start"
                require(now[style, rate][k] < base[k], (style, k))
            require(
                now["Vocal", rate]["close50"] < 0.01
                and now["Guitar", rate]["close50"] > 6,
                "phrase bridge",
            )
            require(now["Clean", rate]["max_step"] < 0.06, "clean step")
        print(
            rate,
            "Hz first ms loss (dB), Classic / Drums / Pro-G Classic:",
            base["first"],
            d["first"],
            reference["first"],
        )


if __name__ == "__main__":
    check(Path(sys.argv[1]), "--drums-only" in sys.argv)
