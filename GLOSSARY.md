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
- **Expanded View**: the advanced row of controls on the slab, every control the main row leaves out, in three groups: Timing (the Attack, Hold and Release trims), Key filter (Low cut and High cut, Key Listen, Detection Source) and Detection (Gate Ratio, Gate Knee, Hysteresis, Gate Lookahead and its switch), shown by the Show advanced button; the slab grows upwards to hold it. It is how this editor is shown, not part of a Preset or the saved state; a newly opened editor of the same plugin instance shows it as it was left.
- **Gate Source**: what the Gate is on: Drums, Vocals, Guitar or Bass, picked with the footer's Source chip (comp1's Style chip). A host parameter, saved with the session and Presets. Picking one writes its settings as one undo step: Gate Ratio, Gate Knee, Hysteresis, the Key filters, Gate Lookahead off, Character at the middle of its path and the timing trims off; Gate Threshold and Gate Range stay, as they belong to the track. Drums and Vocals keep sound between hits low; Guitar and Bass are noise gates.
- **Character**: Gate Character, the host parameter that sets the Gate's attack, hold and release together on one knob, Tight to Natural, along the Gate Source's path. The path runs through every Factory Preset for that source (each time moves on a log scale between neighbouring points), so a Preset is a point on the knob and loading one moves the knob there. It always reads where it sits, whatever the trims do.
- **Timing trims**: Gate Attack Trim, Gate Hold Trim and Gate Release Trim, host parameters that nudge each time from where Character sets it, a quarter to four times (x0.25 to x4.00, none in the middle). Their knobs in the advanced row read the time the Gate uses.
- **Depth**: the main row's and the graph's name for Gate Range: how far the gaps go down.
- **Timing inset**: the Gate opening and closing drawn in the graph's corner, with a handle each for the attack, hold and release, placed by the time the Gate uses; dragging one moves that time by its trim, and a double-click takes the trim off.
- **Gate Threshold line**: the line across the Level and Gain Reduction Graph at Gate Threshold, on the graph's 60 dB scale, with a pill at its left that reads the value. Dragging it sets Gate Threshold (Shift for fine), and a double-click resets it; below -60 dB it is not drawn.
- **Gate state**: the word in the graph's top-left corner, Open, Closed (Gate mode, some gain reduction), Ducking (Duck mode) or Bypassed.
