# gate1 and Pro-G Classic

The historical comparison below uses gate1 Classic. See [Style results](STYLES.md) for the new responses.

For a close mic, start with gate1's fast opening. If the first edge still sounds soft, try 1 ms Lookahead. Enabling it costs 10 ms of host latency at any advance. At 1 ms Attack, try 5 ms advance instead. Longer advance also lets more of the preceding gap through.

These are electrical measurements on synthetic bursts. They describe specific settings and signals. They cannot establish which plugin sounds better on a recording.

## First millisecond

Loss in dB at 48 kHz, measured from energy in the first millisecond of a 100 ms hit. Smaller means more attack gets through.

| Attack / advance (ms) | gate1 −12 dBFS | Pro-G −12 dBFS | gate1 −36 dBFS | Pro-G −36 dBFS |
|---|---:|---:|---:|---:|
| 0.1 / off | 1.41 | 0.03 | 2.28 | 0.56 |
| 1 / off | 21.37 | 3.83 | 23.35 | 5.87 |
| 5 / off | 35.83 | 28.24 | 36.54 | 30.17 |
| 1 / 2 | 3.31 | 0.00 | 3.65 | 0.00 |
| 1 / 5 | 0.17 | 0.00 | 0.19 | 0.00 |

Both use −40 dB threshold, 40 dB range, 100:1, hard knee, 20 ms Hold, 100 ms Release and internal detection. gate1 has zero Hysteresis for these runs. Pro-G Classic has no corresponding host parameter. Pro-G uses Oversampling Off. Both are fully wet with unity trims. All hits start from a settled closed gate. A shared time label gives different envelopes. With a 2 ms hit at −12 dBFS and 5 ms Attack even the second millisecond loses 29.39 dB in gate1 and 15.30 in Pro-G.

**Separate startup check.** The 0.05 ms rows use gate1's plugin settings of 40 ms Hold, 150 ms Release, infinite Ratio and 6 dB Hysteresis. With advance off the loud and quiet hits lost 0.37 and 1.16 dB respectively. At 1 ms advance both lost less than 0.01 dB. These settings differ from the bare Engine defaults. Keep the one-pole timing in dB and existing presets. The editor explains Lookahead on Attack and the detector's peak memory on Hold.

## Closing, retriggering and expansion

- After the loud 100 ms hit at 1 ms Attack, gate1 reached 20 dB attenuation at 99.5 ms and Pro-G at 111.5 ms. gate1's peak detector retains the last peak for 10 ms. Add Hold and approximately 0.693 × Release to reach half the 40 dB cut, then subtract advance. With Hold at zero, gate1 took 79.5 ms. At 25 ms Release with 20 ms Hold it took 47.5 ms.
- Two loud 20 ms hits 20 ms apart passed the second onset unattenuated in both. Across a 100 ms gap, maximum attenuation was 20.04 / 16.83 dB (gate1 / Pro-G). The next first millisecond lost 11.52 / 2.83 dB. A deeper gap can cost more of the next hit.
- At 100:1, Pro-G attenuated a rising −44 dBFS plateau by 40 dB and left the same falling plateau open. gate1 at zero Hysteresis cut both. Its hard gate at 6 dB Hysteresis reproduced the observed history dependence. This does not identify Pro-G's internal threshold.
- At 2:1 with zero knee on a rising −60 dBFS input, gate1 applied 20.00 dB attenuation and Pro-G 12.09 dB. gate1 follows one extra dB of cut per dB below Threshold, up to Depth. Check bleed by ear when transferring settings.

## Protocol and evidence

[Saved CSVs](evidence) come from gate1 63366aa with PlugKit 711b018 and Pro-G 1.42 on Apple silicon. Repeating both captures after the editor change reproduced all six tables byte for byte. Each render starts reset, with identical stereo float32 channels, 512-frame blocks, 48 or 96 kHz and a 1 kHz sine stepped on whole cycles. Pedalboard compensates reported latency. Loss is 10 log10 of input power divided by output power over each millisecond. Values are rounded to four decimals.

- **hits.csv** uses a −60 dBFS peak background for 1200 ms on either side. Times are ms except latency in samples. pre is 10 ms before onset. first and last cover the hit edges. gap5, gap50 and gap130 are the indicated millisecond of the following background. half_ms is the first upward crossing of 20 dB attenuation between tail windows, reported at the later window centre. This skips an initially incomplete opening. settled samples the window starting 1100 ms after the hit.
- **gaps.csv** uses 1/20/100 ms timing without advance. max_loss is the largest cut between hits. next_first covers the first millisecond of the second hit.
- **curve.csv** steps from −60 to −36 dBFS and back, one second per level, averaging loss from 950 to 990 ms. Ratio 0 encodes infinity. falling 1 marks the return path. Pro-G hysteresis 0 means no control was set.
- **Engine tests** in [GateTest.cpp](../../tests/engine/GateTest.cpp) use deterministic drum proxies at 48 kHz. A noise hit bridges 6 ms to an 80 Hz ring with Hold zero and Hysteresis 6 dB. Removing Hysteresis cuts the ring. A 1 kHz External Key High-Pass rejects a 60 Hz kick while admitting a noise burst. A quiet close-mic hit and ring exercise automatic and fixed thresholds directly on the pinned PlugKit GateStage. gate1 exposes manual timing only. These tests address #44 independently of the VST3 comparison in #115.

## Repeat from the repository root

Use a licensed local Pro-G installation, factory defaults and a separate process per binary. Adjust paths for other build layouts. No audio files or third-party binaries are stored here.

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DGATE1_LTO=OFF
cmake --build build --target gate1_VST3 gate1_engine_tests gate1_plugin_tests
build/tests/gate1_engine_tests
build/tests/gate1_plugin_tests
python3.12 -m venv build/lab
. build/lab/bin/activate
python -m pip install numpy==2.6.0 pedalboard==0.9.26
lab=tools/gate-lab
python "$lab/capture.py" build/plugin/gate1_artefacts/Release/VST3/gate1.vst3 build/results/gate1
python "$lab/capture.py" "/Library/Audio/Plug-Ins/VST3/FabFilter Pro-G.vst3" build/results/pro-g --pro-g
python "$lab/check.py" build/results
diff -ru "$lab/evidence" build/results
```

Without plugins, run `python3 tools/gate-lab/check.py tools/gate-lab/evidence`. The checker verifies complete tables, finite numbers, latency, settled depth, attack ordering, lookahead improvement and gap trends. For gate1 it also checks half-depth timing within 1.1 ms, startup and lookahead loss limits, and expansion, knee and hysteresis within 0.01 dB. Inspect the diff for smaller changes and Pro-G version differences. The licensed comparison runs locally. The C++ tests run in CI.
