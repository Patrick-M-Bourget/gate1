"""Paired Gate style captures. Render one VST3 per process."""

import argparse
import csv
import hashlib
from math import gcd
from pathlib import Path

import numpy as np
import soundfile as sf
from capture import configure, load_plugin, render
from scipy.signal import resample_poly

SOURCES = {
    "drums": "Loops/Drums/Full/Drum and Bass Rolling 170 bpm.wav",
    "vocal": "Loops/Tonal/Vocal/Vocal Patience Main and Harmonies.wav",
    "guitar": "Loops/Tonal/Guitar/Guitar Loop Abmin 160 bpm.wav",
    "bass": "One Shots/Instrument/Bass/Bass Guitar Feel.wav",
}


def audio(p, rate, x, block=512):
    y = p.process(np.tile(x.astype(np.float32), (2, 1)), rate, buffer_size=block)
    if y.shape != (2, len(x)) or not np.isfinite(y).all():
        raise ValueError("invalid output")
    return y[0].astype(float)


def loss(x, y):
    return 10 * np.log10(np.sum(x * x) / max(1e-24, np.sum(y * y)))


def record(p, plugin, style, rate, root):
    ref = plugin == "pro-g"

    def setup(**kw):
        configure(p, ref, **kw)
        if plugin != "before":
            p.style = style
            if p.style != style:
                raise ValueError(style)

    row = {"plugin": plugin, "style": style, "rate": rate}
    for a, lead, name in [
        (1, 0, "first"),
        (0.1, 0, "fast"),
        (5, 0, "slow"),
        (1, 2, "ahead"),
    ]:
        setup(attack=a, advance=lead)
        gr = render(p, rate, [(1200, -60), (2, -12), (1200, -60)])
        row[name] = gr[1200]
        if p.reported_latency_samples != (rate // 100 if lead else 0):
            raise ValueError("latency")
        if name == "first":
            row.update(second=gr[1201], close50=gr[1251], depth=gr[-100])
    setup()
    gr = render(p, rate, [(1200, -60), (20, -12), (100, -60), (20, -12), (1200, -60)])
    row.update(gap=gr[1319], retrigger=gr[1320])
    ms = rate // 1000
    # Bounded noise just below threshold, so no sample should trigger the gate.
    x = np.random.default_rng(119).uniform(-1, 1, rate * 2) * 10 ** (-41 / 20)
    y = audio(p, rate, x)
    row["bleed"] = loss(x[-rate // 2 :], y[-rate // 2 :])
    # Opening on a DC step isolates envelope jumps from the carrier.
    x = np.r_[np.full(rate, 0.001), np.full(rate // 2, 0.25)]
    y = audio(p, rate, x)
    row["max_step"] = np.max(abs(np.diff(y[rate : rate + ms * 10]))) / 0.25
    if plugin != "pro-g" and not np.array_equal(y, audio(p, rate, x, 37)):
        raise ValueError("block dependence")
    setup(hold=0, release=10)
    for hz in (30, 60, 120):
        x = np.sin(2 * np.pi * hz * np.arange(rate * 2) / rate) * 10 ** (-39.9 / 20)
        y = audio(p, rate, x)
        row[f"tone{hz}"] = loss(x[-rate:], y[-rate:])
        if hz == 30:
            spec = abs(np.fft.rfft(y[-rate:]))
            row["third_dbc"] = 20 * np.log10(max(1e-12, spec[90]) / spec[30])
    setup(attack=5, hold=0, release=50, ratio=2, knee=6)
    gr = render(p, rate, [(1200, -60), (100, -12), (200, -44), (500, -60)])
    row.update(soft_first=gr[1200], soft_tail=gr[1399])
    setup()
    for name, file in SOURCES.items():
        path = root / file
        data, sr = sf.read(path, always_2d=True)
        g = gcd(sr, rate)
        x = resample_poly(data[: 4 * sr, 0], rate // g, sr // g)
        x = x / max(abs(x)) * 10 ** (-12 / 20)
        # Replay after a settled gap. First 5 ms from first threshold crossing.
        i = np.flatnonzero(abs(x) > 0.01)[0]
        bg = np.full(rate * 2, 0.001)
        y = audio(p, rate, np.r_[bg, x, bg])[len(bg) : len(bg) + len(x)]
        row[name + "_start"] = loss(x[i : i + 5 * ms], y[i : i + 5 * ms])
        row[name + "_total"] = loss(x, y)
    return row


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("path", type=Path)
    parser.add_argument("plugin", choices=["before", "gate1", "pro-g"])
    parser.add_argument("out", type=Path)
    parser.add_argument("styles", nargs="+")
    parser.add_argument(
        "--samples",
        type=Path,
        default=Path(
            "/Applications/Ableton Live 12 Suite.app/Contents/App-Resources/Core Library/Samples"
        ),
    )
    a = parser.parse_args()
    for file in SOURCES.values():
        print(hashlib.sha256((a.samples / file).read_bytes()).hexdigest(), file)
    p = load_plugin(str(a.path.resolve()))
    with a.out.open("w", newline="") as f:
        writer = None
        for style in a.styles:
            for rate in (48000, 96000):
                row = record(p, a.plugin, style, rate, a.samples)
                if writer is None:
                    writer = csv.DictWriter(f, fieldnames=row, lineterminator="\n")
                    writer.writeheader()
                writer.writerow(
                    {
                        k: round(v, 5) if isinstance(v, float) else v
                        for k, v in row.items()
                    }
                )
