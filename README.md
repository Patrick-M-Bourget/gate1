# gate1

An audio effect plugin (VST3, AU, AAX, CLAP and Standalone) built on [plugkit](https://github.com/Patrick-M-Bourget/plugkit), pinned at `PLUGKIT_TAG` in `plugkit.conf`. It started from plugkit's new-plugin template at 209d2d615597c9552c5d640b7c734d70fe327bc7.

## Choosing a Style

In the footer, choose **Drums** to keep the leading edge of a hit without adding latency. Try **Bass** if low notes flutter, **Vocal** to bridge short gaps, **Guitar** for pick attacks or **Clean** for a smoother opening. **Classic** is the original response and the default. Switching Style keeps the knob settings. Duck remembers the selection and disables it until Gate returns.

**Mark opening** works on mono 48 kHz with Clean Gate, internal key, unity input, centred pan and no key filters, lookahead, Key Listen or bypass. Capture six seconds and mark the quietest wanted event and a separate background interval on that recording. Preview first. If the marks overlap, include a tail or lack separation, recapture. Later quieter events may be missed. **Apply Threshold** sets Gate Threshold in one undoable edit. Close follows Threshold minus Hysteresis. Hysteresis, Depth and timing stay fixed. A preview never writes settings.

[Style measurements, presets and reproduction](tools/gate-lab/STYLES.md) · [Drums screenshot](screenshots/improve/transient-opening/drums.png)

## Layout

- [Gate lab](tools/gate-lab/README.md) compares transient loss, retriggering and expansion against Pro-G, with local VST3 rerun instructions.

- `engine/`: the DSP Engine, plain C++ with no JUCE (the `engine_has_no_juce` test checks it). It is plugkit's Gate with its Key filters, Key Listen, the Output section (Output Gain, Pan, Phase Invert and Auto Gain) and Global Bypass.
- `plugin/`: the Plugin Shell. The host parameters (`Parameters.*`), the processor with its Session (Presets, A/B Compare, undo and redo), and the editor on plugkit's Editor Shell. The 960 × 640 editor opens on Level with GR and Output meters alongside the graph. Detector switches to the key spectrum, where Low Cut and High Cut share a slope. Hold the headphones button to hear the filtered key. Ratio, Attack, Threshold, Release and Depth share a single row. The Ratio, Threshold and Release rings adjust Knee, Hysteresis and Hold respectively. Drag the graph guides and Timing inset to edit the same settings. The header ends with Global Bypass. In and Key sit on the left of the footer. Choose Gate or Duck in Mode. Lookahead shows Off or the selected advance. Open it to adjust the time and check host delay. Out and UI Scale follow. Use the header presets for starting sounds. Attack, Hold and Release are independent times in milliseconds. Depth displays the cut in dB.
- `presets/factory/`: the Factory Presets, bundled into the plugin.
- `tests/`: the Engine tests, the Plugin Shell tests on plugkit's editor harness, and the host check that plugkit's `validate` stage runs on the built VST3 and AU (every main and Sidechain layout keys the Gate).

## What plugkit offers

Before writing a DSP stage, a control, a meter or a test helper, look for it in plugkit. Its `README.md` lists every header under "Every header": the filters, glides, crossfade, delay line, Dry/Wet, oversampling and saturation, the dynamics kit (Transfer Curve, detector, Auto Release, Detection EQ, sidechain delay, Lookahead and the Gate), the taps and meters, the session state, the Analyzer, Staple's controls, the test helpers (signals, measurements, spectra, render checks, allocation counts) and the editor harness. Its `GLOSSARY.md` defines the terms they share. Both are in `.deps/plugkit-src/` once the first build has run, at the `PLUGKIT_TAG` this plugin pins.

## Building and checking

On macOS or Windows (Git Bash), from this folder, with a plugkit checkout at `$PLUGKIT`:

```
"$PLUGKIT/scripts/check.sh" build
"$PLUGKIT/scripts/check.sh" test
"$PLUGKIT/scripts/check.sh" validate
"$PLUGKIT/scripts/check.sh" docs
```

The first build fetches JUCE and plugkit into `.deps/`. From then on the git hooks, which `core.hooksPath` points at `.deps/plugkit-src/.githooks`, build and test before each commit. CI (`.github/workflows/ci.yml`) runs the same stages on every push and pull request.

## Before the first release

- Check the plugin and manufacturer codes, the bundle ID and the Preset extension: hosts and saved sessions keep them, so they are permanent once released.
