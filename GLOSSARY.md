# Glossary

gate1's own terms. The terms it shares with every plugin on plugkit (Engine, Plugin Shell, Global Bypass, Output Gain, Preset, A/B Compare, the dynamics kit's Threshold, Ratio, Transfer Curve, Gate and the rest) are defined in plugkit's GLOSSARY.md, at the `PLUGKIT_TAG` in `plugkit.conf` (`.deps/plugkit-src/GLOSSARY.md` once built). Define a term here only where gate1 narrows or adds to one.

- **Engine**: the DSP, plain C++ with no JUCE (`engine/`).
- **Plugin Shell**: the JUCE processor around the Engine: host parameters, saved state and the editor (`plugin/`).
- **Output Gain**: the level applied to the output, -24 dB to +24 dB, gliding to each new value.
- **Global Bypass**: plays the input unchanged. It belongs to no Preset or A/B side, and Cmd-B toggles it.
- **Factory Preset**: a Preset bundled with the plugin, from `presets/factory/`.
- **User Preset**: a Preset the user saved, in Documents/gate1/Presets.
- **Gate**: plugkit's Gate is the whole of gate1's DSP, between the Key filters and Output Gain. Gate Range runs 0 dB to 90 dB, Gate Ratio 1.5:1 to ∞:1 (its travel even in 1 - 1/Ratio, so the top of the knob is the hard gate), Hysteresis 0 dB to 12 dB.
- **Gate Lookahead**: plugkit's, with a 10 ms budget at every sample rate. On, gate1 reports those 10 ms as its latency whatever the Gate Lookahead knob says, so moving the knob never changes the latency; off, it reports none.
- **Key filters**: gate1's Detection EQ, cut down to its High-pass and Low-pass at 12 dB/oct, each with its own on/off. They shape what the Gate hears on Internal or External, never the sound.
- **Key Listen**: gate1's Detection Audition: plays what the Gate hears, after the Key filters, in place of the output. It is not a host parameter and is not saved in a session or Preset, so it is always off when a session opens.
- **Expanded View**: the advanced row of controls on the slab, for set-once and fine-tuning controls (Detection Source, Gate Knee, Hysteresis, Gate Lookahead and its switch), shown by the chevron on the slab's bell; the slab grows upwards to hold it. It is how this editor is shown, not part of a Preset or the saved state; a newly opened editor of the same plugin instance shows it as it was left.
- **Gate Threshold line**: the line across the Level and Gain Reduction Graph at Gate Threshold, on the graph's 60 dB scale, with a pill at its left that reads the value. Dragging it sets Gate Threshold (Shift for fine), and a double-click resets it; below -60 dB it is not drawn.
- **Gate state**: the word in the graph's top-left corner, Open, Closed (Gate mode, some gain reduction), Ducking (Duck mode) or Bypassed.
