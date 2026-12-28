"""Capture a factory-default gate1 or Pro-G VST3 in a fresh process."""

import argparse
import csv
import re
from pathlib import Path

import numpy as np
from pedalboard import load_plugin


def number(text):
    return float(re.match(r"[+-]?[0-9.]+", text).group()) * (
        1000 if " sec" in text else 1
    )


def set_number(v, target):
    # Centre of the display interval, with exact endpoints where possible.
    edges = []
    for upper in (False, True):
        lo, hi = 0, 1
        for _ in range(23):
            mid = (lo + hi) / 2
            value = number(v.get_text_for_raw_value(mid))
            if value < target or (upper and value == target):
                lo = mid
            else:
                hi = mid
        edges.append(hi)
    v.raw_value = 0 if target == 0 else sum(edges) / 2
    if number(v.string_value) != target:
        raise ValueError((v, target))


def configure(
    p, ref, attack=1, hold=20, release=100, advance=0, ratio=100, hysteresis=0, knee=0
):
    if ref:
        p.style = "Classic"
        p.lookahead_enabled = bool(advance)
        if (
            p.lookahead_enabled != bool(advance)
            or p.style != "Classic"
            or p.oversampling != "Off"
        ):
            raise ValueError("Check Pro-G defaults")
        names = {
            k: k
            for k in (
                "threshold",
                "range",
                "attack",
                "hold",
                "release",
                "ratio",
                "knee",
                "lookahead",
            )
        }
    else:
        p.gate_lookahead_on = bool(advance)
        if (
            p.gate_lookahead_on != bool(advance)
            or p.auto_gain
            or p.gate_mode != "Gate"
            or p.key_high_pass
            or p.key_low_pass
        ):
            raise ValueError("Check gate1 defaults")
        set_number(p.parameters["hysteresis_db"], hysteresis)
        names = {
            k: "gate_" + k + "_" + unit
            for k, unit in zip(
                (
                    "threshold",
                    "range",
                    "attack",
                    "hold",
                    "release",
                    "knee",
                    "lookahead",
                ),
                ["db", "db", "ms", "ms", "ms", "db", "ms"],
                strict=True,
            )
        }
        names["ratio"] = "gate_ratio"
    for k, v in {
        "threshold": -40,
        "range": 40,
        "attack": attack,
        "hold": hold,
        "release": release,
        "lookahead": advance,
        "knee": knee,
        "ratio": ratio,
    }.items():
        param = p.parameters[names[k]]
        if k == "ratio" and not ref:
            param.raw_value = 1 if not ratio else 1 - 1.5 / ratio
            if param.string_value != (f"{ratio:.2f}" if ratio else "∞"):
                raise ValueError(param)
        else:
            set_number(param, v)


def render(p, rate, parts):
    # Identical stereo. All segments span whole 1 kHz periods.
    n = rate // 1000
    x = np.concatenate([np.full(ms * n, 10 ** (db / 20)) for ms, db in parts])
    x = (x * np.sin(2 * np.pi * np.arange(len(x)) / n)).astype(np.float32)
    y = p.process(np.tile(x, (2, 1)), rate, buffer_size=512)
    if y.shape != (2, len(x)) or not np.isfinite(y).all():
        raise ValueError("Invalid render")

    def power(a):
        return np.mean(a.astype(float).reshape(-1, n) ** 2, axis=1)

    return 10 * np.log10(power(x) / np.maximum(power(y[0]), 1e-20))


def capture(p, ref, out):
    out.mkdir(parents=True, exist_ok=True)

    def save(name, header, rows):
        with (out / (name + ".csv")).open("w", newline="") as f:
            writer = csv.writer(f, lineterminator="\n")
            writer.writerow(header.split())
            for row in rows:
                writer.writerow([round(x, 4) for x in row])

    hits, curves, gaps = [], [], []
    if not ref:
        for k, v in {
            "gate_attack_ms": "0.050",
            "gate_release_ms": "150.00",
            "gate_hold_ms": "40.00",
            "gate_ratio": "∞",
            "hysteresis_db": "6.00",
            "gate_threshold_db": "-40.00",
            "gate_range_db": "40.00",
            "gate_lookahead_on": "Off",
        }.items():
            if p.parameters[k].string_value != v:
                raise ValueError(f"Restore factory Default before running ({k})")
    for rate in (48000, 96000):
        for attack, hold, release, advance in [
            (1, 20, 100, 0),
            (0.1, 20, 100, 0),
            (5, 20, 100, 0),
            (1, 0, 100, 0),
            (1, 20, 25, 0),
            (1, 20, 100, 2),
            (1, 20, 100, 5),
        ] + ([] if ref else [(0.05, 40, 150, 0), (0.05, 40, 150, 1)]):
            startup = attack == 0.05
            configure(
                p,
                ref,
                attack,
                hold,
                release,
                advance,
                0 if startup else 100,
                6 if startup else 0,
            )
            for db, duration in [(-36, 100), (-12, 100), (-12, 2)]:
                loss = render(p, rate, [(1200, -60), (duration, db), (1200, -60)])
                tail = loss[1200 + duration :]
                close = np.flatnonzero((tail[1:] >= 20) & (tail[:-1] < 20)) + 1
                hits.append(
                    (
                        rate,
                        attack,
                        hold,
                        release,
                        advance,
                        db,
                        duration,
                        p.reported_latency_samples,
                        loss[1190],
                        loss[1200],
                        loss[1200 + duration - 1],
                        tail[4],
                        tail[49],
                        tail[129],
                        close[0] + 0.5 if len(close) else -1,
                        tail[1100],
                    )
                )
        configure(p, ref)
        for gap in (5, 20, 40, 100, 250):
            loss = render(
                p, rate, [(1200, -60), (20, -12), (gap, -60), (20, -12), (1200, -60)]
            )
            gaps.append((rate, gap, loss[1220 : 1220 + gap].max(), loss[1220 + gap]))
        for ratio, hyst, knee in [(100, 0, 0), (2, 0, 0), (2, 0, 6)] + (
            [] if ref else [(0, 6, 0), (0, 0, 0)]
        ):
            configure(p, ref, ratio=ratio, hysteresis=hyst, knee=knee)
            levels = [-60, -48, -44, -42, -41, -39, -36]
            steps = levels + levels[-2::-1]
            loss = render(p, rate, [(1000, level) for level in steps])
            for i, db in enumerate(steps):
                curves.append(
                    (
                        rate,
                        ratio,
                        hyst,
                        knee,
                        int(i >= len(levels)),
                        db,
                        np.mean(loss[i * 1000 + 950 : i * 1000 + 990]),
                    )
                )
    save("gaps", "rate gap max_loss next_first", gaps)
    save(
        "hits",
        "rate attack hold release advance db duration latency pre first last gap5 gap50 gap130 half_ms settled",
        hits,
    )
    save("curve", "rate ratio hysteresis knee falling db loss", curves)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("plugin", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--pro-g", action="store_true")
    args = parser.parse_args()
    capture(load_plugin(str(args.plugin.resolve())), args.pro_g, args.output)
