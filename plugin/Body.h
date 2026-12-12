#pragma once

// gate1's editor body: the Level and Gain Reduction Graph with its Gate Threshold line, the Gain Reduction meter and
// the Output Meter above, and the controls below, in two groups: the Gate (Gate Mode, Gate Threshold, Gate Range, Gate
// Ratio, Gate Attack, Gate Hold, Gate Release) and the Key (Detection Source, the Key filters and Key Listen). The
// expanded view adds a row under them for Gate Knee, Hysteresis and Gate Lookahead with its switch.

#include "PluginProcessor.h"
#include "plugkit/ui/EditorTick.h"
#include "plugkit/ui/GainReductionMeter.h"
#include "plugkit/ui/LevelGraph.h"
#include "plugkit/ui/LevelHistory.h"
#include "plugkit/ui/MeterLabel.h"
#include "plugkit/ui/OutputMeter.h"
#include "plugkit/ui/staple/controls/ChoiceChip.h"
#include "plugkit/ui/staple/controls/IconButton.h"
#include "plugkit/ui/staple/controls/Knob.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>
#include <vector>

namespace gate1
{

// A knob on one host parameter, with its name under it in the kit's label style. The knob is named, titled and
// tooltipped with the parameter's name, as a test finds it.
class LabelledKnob final : public juce::Component
{
public:
    LabelledKnob (juce::RangedAudioParameter& parameter, const juce::String& label);

    staple::Knob& knob() { return dial; }
    void resized() override;
    void paint (juce::Graphics& g) override;

    static constexpr int labelHeight = 16;
    int idealWidth() const { return std::max (dial.getIdealSize(), 64); }
    int idealHeight() const { return dial.getIdealSize() + labelHeight; }

private:
    staple::Knob dial;
    juce::SliderParameterAttachment attachment;
    juce::String label;
};

// A line across the Level and Gain Reduction Graph at Gate Threshold, on the graph's dB scale (0 dB at the top,
// LevelGraph::scaleDb down at the bottom); none while Gate Threshold is under the scale. Read on the editor's tick. It
// takes no mouse input, and a screen reader skips it: Gate Threshold's knob reads the same value.
class ThresholdLine final : public juce::Component, private plugkit::ui::EditorTick::Client
{
public:
    explicit ThresholdLine (PluginProcessor& processor);

    // Where the line is, as a share of the height down from the top, or nothing while it is under the scale.
    std::optional<float> position() const;
    void paint (juce::Graphics& g) override;

private:
    void tick (double) override;
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

    PluginProcessor& processor;
    double shownDb = 0.0;
};

class Body final : public juce::Component, private plugkit::ui::EditorTick::Client
{
public:
    explicit Body (PluginProcessor& processor);
    ~Body() override;

    void resized() override;
    void paint (juce::Graphics& g) override;

    // Whether the expanded view's row shows. Held by the processor, so it stays while the editor closes and opens
    // again; it is in no session or Preset.
    bool isExpanded() const;
    void setExpanded (bool expanded);

    plugkit::ui::LevelGraph& levelGraph() { return graph; }
    ThresholdLine& thresholdLine() { return threshold; }
    plugkit::ui::GainReductionMeter& gainReductionMeter() { return reduction; }
    plugkit::ui::OutputMeter& outputMeter() { return output; }
    // The knob on the host parameter with this ID.
    staple::Knob& knob (const juce::String& parameterId);
    staple::ChoiceChip& gateModeChip() { return gateMode; }
    staple::ChoiceChip& detectionSourceChip() { return detectionSource; }
    staple::ChoiceChip& lookaheadChip() { return lookaheadOn; }
    staple::IconButton& keyHighPassButton() { return keyHighPass; }
    staple::IconButton& keyLowPassButton() { return keyLowPass; }
    staple::IconButton& keyListenButton() { return keyListen; }
    staple::IconButton& expandButton() { return expand; }

    static constexpr int meterWidth = 44, gap = 12, chipHeight = 24, buttonSize = 28, groupLabelHeight = 18;

private:
    // Dims Gate Ratio and Gate Knee in Duck, where they do nothing, and follows Key Listen.
    void tick (double) override;
    LabelledKnob& addKnob (const juce::String& parameterId, const juce::String& label);
    juce::RangedAudioParameter& parameter (const juce::String& id);

    PluginProcessor& processor;
    plugkit::ui::LevelHistory<LevelRecord> history;
    plugkit::ui::LevelGraph graph;
    ThresholdLine threshold;
    plugkit::ui::GainReductionMeter reduction;
    plugkit::ui::MeterLabel reductionLabel { "GR" };
    plugkit::ui::OutputMeter output;
    plugkit::ui::MeterLabel outputLabel { "Out" };

    staple::ChoiceChip gateMode, detectionSource, lookaheadOn;
    staple::IconButton keyHighPass { "Key High-Pass", staple::Icon::lowCut };
    staple::IconButton keyLowPass { "Key Low-Pass", staple::Icon::highCut };
    staple::IconButton keyListen { "Key Listen", staple::Icon::headphones };
    staple::IconButton expand { "Expanded View", staple::Icon::more };
    std::unique_ptr<juce::ButtonParameterAttachment> keyHighPassAttachment, keyLowPassAttachment;
    std::vector<std::unique_ptr<LabelledKnob>> knobs;
    // The knobs of the main row's two groups and of the expanded row, in the order they are laid out.
    std::vector<LabelledKnob*> gateKnobs, keyKnobs, expandedKnobs;
};

} // namespace gate1
