# gate1

- Read `CODING_STANDARDS.md` (plugkit's, copied byte for byte; `check.sh docs` holds it equal) and `GLOSSARY.md` before changing code.
- Before writing a DSP stage, a control, a meter, a test helper or CMake of your own, look for it in plugkit. Its checkout is at `.deps/plugkit-src` once the first build has run (or clone plugkit at `PLUGKIT_TAG`). Its `README.md` lists every header under "Every header", with how to link plugkit-ui, build a plugin and run the check harness, and its `GLOSSARY.md` defines the terms it shares with every plugin (the dynamics kit's Transfer Curve, Gate and Lookahead among them). Use the same terms here.
- The Engine (`engine/`) stays plain C++ with no JUCE. The Plugin Shell (`plugin/`) reads the host parameters into `Settings` once a block and hands them to the Engine.
- Shared code lives in plugkit. Change it there, release a tag, and bump `PLUGKIT_TAG` in `plugkit.conf`. Until a release has it, `PLUGKIT_TAG` may be a full commit hash on plugkit's main (never a branch); move it to the release once tagged. What plugkit has is what that tag has: a header on plugkit's main but not in `.deps/plugkit-src` needs the bump first.
- Check with plugkit's harness from this folder: `<plugkit>/scripts/check.sh build`, then `test`, `validate` and `docs`.

## Map (keep current)

**Keep this section current:** a PR that changes what it describes (views, parameters, plugkit pieces used, build steps) updates it in the same PR. A weekly check opens a small PR for any drift. README.md's "Layout" has the folder-by-folder detail.

- **Views and layout**. One 960 × 640 window opens on Level with editable Threshold, Depth and Close guides and the Timing inset. Detector shows the filtered key spectrum and two cut nodes with one shared slope. GR and Output meters stay on the right. The fixed row contains Ratio (Knee ring), Attack, Threshold (Hysteresis ring), Release (Hold ring) and Depth. Key follows Input in the footer. Style, Gate/Duck and Lookahead precede Output and UI Scale. Mark opening previews one Threshold from two intervals. Apply Threshold uses EditHistory::performGuarded for Apply, Undo and Redo.
- **Parameters and IDs:** `plugin/Parameters.h` / `.cpp`, declared through plugkit's `ParameterTable`. Style (gate_style) follows Mix in the host and is disabled in Duck. Groups: Gate (mode, threshold, range, ratio, absolute attack/hold/release times, knee, hysteresis, lookahead), Key filters and detection, output section, Global Bypass. Never change an ID, range or default unless the issue says so: sessions, presets and automation depend on them.
- **plugkit pieces used:** GateStyle, EnvelopeInset::riseAt, PluginFooter, FooterSelector, GateControls, PresetLibrary::bundledFactoryPresets, Wheel, HeroControl, ParameterRing, RangeRing, EnvelopeInset, LevelGraph, ThresholdLine/DepthLine/CloseLine, GainReductionMeter, OutputPopover, SegmentedSwitch, ChoiceChip, ParameterTable, `dynamics::GateStage`, DetectionEq, MeasuredAutoGain. Look a piece up in plugkit's `docs/COMPONENTS.md` (UI, with opt-in flags and snippets) or README.md "Every header" at the pinned commit (`.deps/plugkit-src/`).
- **plugkit pin:** `PLUGKIT_TAG=` in `plugkit.conf`, a tag or a full 40-char sha on plugkit's `main`, never a branch. A bump is this repo's own PR; check plugkit's commits between the old and new pin for renamed APIs or saved-state changes.
- **Tracking issue:** none open (gate1#27 done). Search open issues for "tracking". Workflow (take the first unticked item, comment when starting, tick after merge): plugkit's `docs/HANDOFF.md`.

## Building on Linux (the container)

`check.sh` refuses Linux; CI on macOS and Windows is the gate. To build, test and take screenshots here:

```
sudo apt-get install -y libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libxcomposite-dev libasound2-dev \
  libfontconfig1-dev libgl1-mesa-dev libcurl4-openssl-dev libgtk-3-dev libwebkit2gtk-4.1-dev ninja-build
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release && cmake --build build --target gate1_engine_tests gate1_plugin_tests
env -u DISPLAY ./build/tests/gate1_plugin_tests "<test name>"
env -u DISPLAY GATE1_SCREENS=/tmp/gate1-shots ./build/tests/gate1_plugin_tests "[.screens]"
```

- Run headless with `env -u DISPLAY` (xvfb crashes). Focus and accessibility cases fail headless; only macOS CI decides those. First build is about 8 to 15 minutes.
- Screenshots for a PR go in project files under `gate1/screenshots/<branch>/`, listed in the PR body. Pat wants them for every UI change.

## Conventions

- pluginval picks a new random seed each run; replay one with `--random-seed 0x...` (not `--seed`, which is ignored). A one-off Windows "Fuzz parameters" death is usually a flake: rerun the seed.
- Values on screen come from plugkit's `ValueText`; host parameter text must read back as itself (`ParameterTable`'s `textRoundTripFailures`).
- `check.sh docs` fails on code citing a closed ticket or one the PR closes, and on a non-ASCII `TEST_CASE` title.
- GitHub rejects review requests to Pat (PRs are authored under Pat's account); set Pat as assignee instead.
- UI rules (Pat): eq1 is the reference look; pair a centre value with a ring value where it fits; toggles like Sync or Auto are icons above their knob; main panel shows the most impactful controls, keep Timing and Detector in the same panel; extend plugkit components with opt-in setters rather than change what works.
