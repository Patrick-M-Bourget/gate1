"""Indicative local host and VST process cost. No timing threshold in CI."""

import sys
from pathlib import Path
from statistics import median
from time import process_time

import numpy as np
from capture import configure, load_plugin

p = load_plugin(str(Path(sys.argv[1]).resolve()))
configure(p, False, hold=0, release=25)
rate = 48000
t = np.arange(rate * 5) / rate
x = np.tile(
    (np.sin(2 * np.pi * t * 1000) * np.where(t % 0.125 < 0.02, 0.25, 0.001)).astype(
        np.float32
    ),
    (2, 1),
)
for style in (
    p.parameters["style"].valid_values if "style" in p.parameters else ["before"]
):
    if style != "before":
        p.style = style
    times = []
    for _ in range(8):
        start = process_time()
        p.process(x, rate, buffer_size=512)
        times.append(process_time() - start)
    print(style, round(1000 * median(times[1:]) / 5, 3), "CPU ms per audio second")
