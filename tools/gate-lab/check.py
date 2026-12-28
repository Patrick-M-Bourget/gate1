"""Check saved or freshly captured gate measurements without plugin dependencies."""

import csv
import math
import sys
from itertools import product
from pathlib import Path


def require(ok, case):
    if not ok:
        raise ValueError(case)


def matrix(path, keys, expected):
    rows = {}
    with path.open() as f:
        for row in csv.DictReader(f):
            values = {k: float(v) for k, v in row.items()}
            key = tuple(values[k] for k in keys.split())
            require(key not in rows and all(map(math.isfinite, values.values())), row)
            rows[key] = values
    require(set(rows) == set(expected), f"Unexpected cases in {path}")
    return rows


def check(path, gate):
    rates = (48000, 96000)
    timings = [
        (1, 20, 100, 0),
        (0.1, 20, 100, 0),
        (5, 20, 100, 0),
        (1, 0, 100, 0),
        (1, 20, 25, 0),
        (1, 20, 100, 2),
        (1, 20, 100, 5),
    ]
    if gate:
        timings.extend([(0.05, 40, 150, 0), (0.05, 40, 150, 1)])
    bursts = [(-36, 100), (-12, 100), (-12, 2)]
    hits = matrix(
        path / "hits.csv",
        "rate attack hold release advance db duration",
        ((r, *t, *b) for r, t, b in product(rates, timings, bursts)),
    )
    for (rate, attack, hold, release, advance, db, duration), row in hits.items():
        require(row["latency"] == (rate / 100 if advance else 0), row)
        require(abs(row["pre"] - 40) < 0.1 and abs(row["settled"] - 40) < 0.1, row)
        require(0 < row["half_ms"] < 300 and -0.01 <= row["first"] <= 40, row)
        if duration == 100:
            require(abs(row["last"]) < 0.01, row)
        if gate:
            expected = 10 + hold + math.log(2) * release - advance
            require(abs(row["half_ms"] - expected) < 1.1, row)
            if attack == 0.05:
                require(row["first"] < (0.01 if advance else 1.4), row)
            if advance == 5:
                require(row["first"] < 0.25, row)
    for r, (db, duration) in product(rates, bursts):

        def first(a, lead, r=r, db=db, duration=duration):
            return hits[r, a, 20, 100, lead, db, duration]["first"]

        require(first(0.1, 0) < first(1, 0) < first(5, 0), (r, db, duration))
        require(first(1, 5) <= first(1, 2) < first(1, 0), (r, db, duration))
    gaps = matrix(path / "gaps.csv", "rate gap", product(rates, (5, 20, 40, 100, 250)))
    for r in rates:
        for metric in ("max_loss", "next_first"):
            vals = [gaps[r, g][metric] for g in (5, 20, 40, 100, 250)]
            require(
                max(map(abs, vals[:2])) < 0.01
                and vals[1] < vals[2] < vals[3] < vals[4],
                vals,
            )
    shapes = [(100, 0, 0), (2, 0, 0), (2, 0, 6)]
    if gate:
        shapes.extend([(0, 6, 0), (0, 0, 0)])
    levels = [-60, -48, -44, -42, -41, -39, -36]
    curve = matrix(
        path / "curve.csv",
        "rate ratio hysteresis knee falling db",
        (
            (r, *s, f, db)
            for r, s, f in product(rates, shapes, (0, 1))
            for db in (levels[:-1] if f else levels)
        ),
    )
    for (_, ratio, hyst, knee, falling, db), row in curve.items():
        require(-0.01 <= row["loss"] <= 40.01, row)
        if gate:
            under = -40 - db - hyst * falling
            if ratio == 2:
                expected = max(0, under)
                if abs(under) < knee / 2:
                    expected = (under + knee / 2) ** 2 / (2 * knee)
            else:
                expected = 40 if under > 0 else 0
            require(abs(row["loss"] - expected) < 0.01, row)
    print(
        path, len(hits), "hits,", len(gaps), "gaps,", len(curve), "curve points passed"
    )


if __name__ == "__main__":
    root = Path(sys.argv[1])
    check(root / "gate1", True)
    check(root / "pro-g", False)
