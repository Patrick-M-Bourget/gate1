# Gate Style lab

Start with **Drums – Fast Opening** for a close mic. Reduce Attack if the hit still loses its edge, or add Lookahead if you can accept 10 ms of host delay. Short attacks can click, especially on bass. Use the Level graph to check what passes between hits.

[Classic](../../screenshots/improve/transient-opening/gate.png) · [Drums](../../screenshots/improve/transient-opening/drums.png) · [Captured tables](evidence/styles) · [Baseline lab](README.md)

## What changes

| Style | Full opening in dB | Peak memory | New factory starting point |
|---|---|---:|---|
| Classic | Original one pole | 10 ms | Existing presets unchanged |
| Clean | Smoothstep, flat at each end | 18 ms | Utility – Clean Expansion |
| Drums | Cubic, fast initial rise | 10 ms | Drums – Fast Opening |
| Vocal | Quadratic | 35 ms | Vocals – Phrase Gate |
| Guitar | Quadratic | 10 ms | Guitar – Pick Attack |
| Bass | Original one pole | 25 ms | Bass – Low Fundamentals |

Style selects a response without loading a preset. Gate Threshold, Ratio, Knee, Hysteresis and Depth retain their transfer law. Memory precedes Hold. Longer memory prevents chatter and can admit extra bleed. The Attack handle remains at the dial time. For a full opening from a closed gate, Classic and Bass remove 63.2% of the initial dB cut in that time. Their inset keeps the original schematic ramp. The other styles complete the opening within Attack and draw the corresponding normalised rise. A partial expansion target uses the original pole. The history graph shows the actual gain reduction. Release remains one pole.

The finite curves use remaining time fraction r. Drums keeps r³ of the starting cut, Vocal and Guitar r², Clean r²(3 − 2r). Each sample scales the current reduction by the ratio of successive residuals. This avoids restarting from full Depth on retriggers. A faster fixed pole was also modelled. Tuning it to leave 0.1% of the cut at Attack predicted 16.76 dB first-window loss at 5 ms, versus 26.88 with the cubic and 28.24 measured on Pro-G Classic. The cubic kept more control over deliberate slow openings.

The appended host choice gate_style uses the order above, starting at zero. Classic fills missing values in v3 sessions and presets. Pre-v3 Source, Character and trims still decode to independent times. No old index is repurposed. The footer remembers Style while Duck disables it. Screen readers use the descriptive menu labels. See the engine, editor, state and factory preset tests for coverage.

## Measurements

At 48 kHz with a −12 dBFS peak 2 ms hit. Values are positive attenuation in dB. Smaller onset and retrigger numbers mean more attack survives. A higher gap number means less bleed. Classic values before and after match at the report precision.

| Response | First ms | First ms with 2 ms advance | 100 ms gap end | Next first ms | 30 Hz loss |
|---|---:|---:|---:|---:|---:|
| gate1 Classic | 21.37 | 3.31 | 20.04 | 11.52 | 2.71 |
| gate1 Drums | 3.62 | 0.00 | 20.04 | 2.71 | 1.78 |
| gate1 Clean | 8.22 | 0.00 | 18.38 | 5.51 | 0.00 |
| gate1 Vocal | 5.41 | 0.00 | 14.37 | 3.17 | 0.00 |
| gate1 Guitar | 5.41 | 0.00 | 20.04 | 3.86 | 1.86 |
| gate1 Bass | 21.37 | 3.31 | 16.81 | 9.81 | 0.00 |
| Pro-G Classic | 3.83 | 0.00 | 16.83 | 2.83 | 0.08 |
| Pro-G Clean | 2.49 | 0.00 | 12.72 | 2.28 | 0.00 |
| Pro-G Vocal | 36.74 | 29.43 | 5.46 | 5.45 | 0.00 |
| Pro-G Guitar | 18.84 | 0.15 | 0.00 | 0.00 | 40.00 |

Pro-G 1.42 has no dedicated Drums or Bass style. Its Vocal passed the bounded noise and Guitar rejected this very low near-threshold tone. Results reflect these settings only. Drums still modulates a near-threshold 30 Hz sine. Bass avoids that modulation while preserving Classic's slower opening.

At 96 kHz Drums measured 3.62 dB vs Pro-G Classic 3.96 dB. At 0.1 ms Attack it measured 0.025 dB at both rates. The unadvanced 48 kHz maximum gain increment rose from 0.0077 in Classic to 0.0407 in Drums (Pro-G Classic 0.0443). This is a discontinuity screen, not a listening test.

### Local programme checks

First 5 ms loss from the first threshold crossing at 48 kHz, using the same controls as the burst test. The source paths and SHA-256 hashes are in [sources.txt](evidence/styles/sources.txt). No recordings are distributed.

| Material | Classic | Selected style | Pro-G reference |
|---|---:|---:|---:|
| Drum loop | 4.29 | Drums 0.21 | Classic 0.23 |
| Vocal | 2.61 | Vocal 0.74 | Vocal 0.18 |
| Guitar loop | 2.46 | Guitar 0.08 | Guitar 4.64 |
| Bass one-shot | 2.12 | Bass 2.12 | Classic 0.04 |

These are onset checks on four local clips. They cannot establish subjective quality or isolate real mic bleed. Tests use the left channel, first four seconds or available duration, polyphase resampling, peak normalisation to −12 dBFS and two seconds of −60 dBFS constant background on each side. The tables also report whole-clip loss.

## Reproduction

Use the [baseline build and Python environment](README.md#repeat-from-the-repository-root) with Python 3.12, NumPy 2.6.0 and Pedalboard 0.9.26. Run from the root. Programme capture requires the listed Ableton Live 12 Suite samples. Pass --samples pointing to the Samples directory if installed elsewhere. The checker alone uses the standard library.

```sh
python -m pip install soundfile==0.14.0 scipy==1.18.1
lab=tools/gate-lab
out=build/style-results
mkdir -p "$out"
cp "$lab/evidence/styles/before.csv" "$out/"
p=build/plugin/gate1_artefacts/Release/VST3/gate1.vst3
python "$lab/styles.py" "/Library/Audio/Plug-Ins/VST3/FabFilter Pro-G.vst3" pro-g "$out/pro-g.csv" Classic Clean Vocal Guitar
python "$lab/styles.py" "$p" gate1 "$out/gate1.csv" Classic Drums
python "$lab/verify_styles.py" "$out" --drums-only
python "$lab/styles.py" "$p" gate1 "$out/gate1.csv" Classic Clean Drums Vocal Guitar Bass > "$out/sources.txt"
python "$lab/verify_styles.py" "$out"
diff -ru "$lab/evidence/styles" "$out"
python "$lab/bench_styles.py" "$p"
```

To regenerate before.csv build ed7ce82 in a separate worktree and run the current styles.py with that VST3, before, output path and Classic. Use a separate process per build. Run `python3 tools/gate-lab/verify_styles.py tools/gate-lab/evidence/styles` to validate the published tables. Review small platform-specific differences before accepting any baseline change.

All styles use the baseline lab's matched 1/20/100 ms timing, −40 dB threshold, 40 dB range, zero knee, 100:1 and gate1 Hysteresis zero unless stated. Windows are 1 ms power ratios. The hit follows 1.2 seconds of −60 dBFS. first and second cover consecutive hit windows, close50 the 50th following window, depth a settled tail. fast and slow change Attack to 0.1 and 5 ms. ahead adds 2 ms advance. gap and retrigger use two 20 ms hits. bleed measures the last 500 ms of two seconds of seeded uniform noise bounded by −41 dBFS. max_step uses a constant step from 0.001 to 0.25 and compares 37 and 512 frame blocks on gate1. tone columns measure the last second at −39.9 dBFS with zero Hold and 10 ms Release. third_dbc measures the 90 Hz bin relative to 30 Hz. soft columns use 2:1, 6 dB knee, 5/0/50 ms and measure the first ms of a 100 ms hit and the 100th ms of its −44 dBFS tail.

The Drums acceptance tests in #118 ran first. The checker guards the recorded onset limits, unchanged gap and closing levels, retrigger improvement, legacy results and low tone stability. C++ tests cover external keys, stereo, switching, memory and timing separately. The local Apple M6 Release smoke benchmark measured 1.26–1.31 CPU ms per second across styles vs 1.30 before, including the Python host. It takes the median of seven five-second renders after warm-up at 48 kHz, 512 frames, with a 20 ms hit every 125 ms. Timing varies with machine load.

## Integration record

The candidate used PlugKit PR #644. After merging it, a fresh dependency fetch resolved 0cc346f11d29c299b3feaadf0baf34961e1cb5fa. The rebuilt Release VST3 reproduced all six baseline CSVs (324 cases) and all three style CSVs (22 style/rate rows including two pre-change controls) byte for byte with the same source hashes. Local suites passed 45 engine and 68 plugin cases. Coverage includes 44.1–192 kHz closing times, a −39 dBFS external ghost note between −41 dBFS bursts, repeatability after prepare, style changes with allocation checks, Duck, presets, menu descriptions, undo, A/B and migration. The legacy test checks the first two knots and their geometric midpoint for all four source indices.
