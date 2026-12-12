#pragma once

// gate1's editor body, laid out as eq1's is: the Level and Gain Reduction Graph fills the window, with the Gain
// Reduction and Output meters at its right, and the controls sit on one floating slab at the bottom centre, its bell
// rising into the graph's fading lower edge. Gate Threshold is a line on the graph that is dragged up and down, with its
// value on a pill at its left.
//
// The controls are placed by how often they are turned. Gate Mode, picked once per use, sits in the graph's top-left
// corner beside the Gate's state. The slab's main row holds the ones turned on every source, large: Gate Threshold,
// Gate Range and Gate Release; then, smaller, Gate Attack, Gate Hold and Gate Ratio (a gentle Ratio is how a vocal is
// expanded rather than gated), and the Key filters with their switches and Key Listen (how a drum's gate ignores the
// other drums). The chevron on the bell opens the advanced row (the Expanded View) above it, for set-once and
// fine-tuning controls: Detection Source, Gate Knee, Hysteresis, and Gate Lookahead with its switch.

#include "PluginProcessor.h"
#include "plugkit/ui/EditorTick.h"
#include "plugkit/ui/GainReductionMeter.h"
#include "plugkit/ui/LevelGraph.h"
#include "plugkit/ui/LevelHistory.h"
#include "plugkit/ui/MeterLabel.h"
#include "plugkit/ui/OutputMeter.h"
#include "plugkit/ui/staple/controls/IconButton.h"
#include "plugkit/ui/staple/controls/Knob.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>
#include <vector>

namespace gate1
{

// A knob on one host parameter, with its name under it in the kit's label style, and no value read-out: the knob's
// own read-out shows the value while it is hovered or dragged. The knob is named, titled and tooltipped with the
// parameter's name, as a test finds it.
class LabelledKnob final : public juce::Component
{
public:
    LabelledKnob (juce::RangedAudioParameter& parameter, const juce::String& label, float diameter);

    staple::Knob& knob() { return dial; }
    void resized() override;
    void paint (juce::Graphics& g) override;

    static constexpr int labelHeight = 16, labelGap = 6;
    int idealHeight() const { return dial.getIdealSize() + labelGap + labelHeight; }

private:
    staple::Knob dial;
    juce::SliderParameterAttachment attachment;
    juce::String label;
};

// A switch between a choice parameter's few choices, all in view at once, one click to pick: a rounded track with a
// raised segment under the chosen one. Each segment is a button titled with its choice, so a screen reader reads
// "Duck, selected". Picking moves the parameter as one gesture, one undo step.
class SegmentedSwitch final : public juce::Component
{
public:
    explicit SegmentedSwitch (juce::RangedAudioParameter& parameter);
    ~SegmentedSwitch() override;

    int chosen() const { return choice; }
    // The segment for a choice, by index.
    juce::Button& segment (int index);
    int idealWidth() const;

    void resized() override;
    void paint (juce::Graphics& g) override;

    static constexpr int height = 26;

private:
    class Segment;
    void show (float value);

    std::vector<std::unique_ptr<Segment>> segments;
    juce::ParameterAttachment attachment;
    int choice = 0;
};

// The line across the Level and Gain Reduction Graph at Gate Threshold, on the graph's dB scale (0 dB at the top,
// LevelGraph::scaleDb down at the bottom), with a pill at its left that reads the value. Dragging the line or the pill
// moves Gate Threshold (Shift for fine), one gesture, one undo step; a double-click sets it back to its default. Under
// the scale it hides; the knob still reaches the rest of the range. A screen reader skips it: Gate Threshold's knob is
// the same control. Takes the mouse only on the line and the pill, so the rest of the graph stays clickable.
class ThresholdLine final : public juce::Component, private plugkit::ui::EditorTick::Client
{
public:
    ThresholdLine (PluginProcessor& processor, juce::RangedAudioParameter& threshold);
    ~ThresholdLine() override;

    // Where the line is, as a share of the height down from the top, or nothing while it is under the scale.
    std::optional<float> position() const;
    // The pill that reads the value, in this component's coordinates.
    juce::Rectangle<float> pillBounds() const;

    void paint (juce::Graphics& g) override;
    bool hitTest (int x, int y) override;
    void mouseEnter (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

    static constexpr float grabDistance = 5.0f;

private:
    void tick (double) override;
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;
    float lineY() const;

    PluginProcessor& processor;
    juce::RangedAudioParameter& parameter;
    juce::ParameterAttachment attachment;
    double shownDb = 0.0;
    float dragStartDb = 0.0f;
    bool hovered = false, dragging = false;
};

// The floating slab the controls sit on (eq1's Band panel, in the amber of gate1's curve): raised, with a bell rising
// from the centre of its top edge, an amber wash from the top centre and an amber hairline along the top, and hairlines
// between the groups. It only paints, and lets every click through to the controls on it and the graph around it.
class ControlSlab final : public juce::Component
{
public:
    ControlSlab();

    void setDividers (std::vector<juce::Rectangle<int>> lines);
    void resized() override;
    void paint (juce::Graphics& g) override;

    static constexpr int bell = 22, paddingTop = 16, paddingSide = 26, paddingBottom = 14;

private:
    juce::Path slab;
    std::vector<juce::Rectangle<int>> dividers;
};

class Body final : public juce::Component, private plugkit::ui::EditorTick::Client
{
public:
    explicit Body (PluginProcessor& processor);
    ~Body() override;

    void resized() override;
    void paintOverChildren (juce::Graphics& g) override;

    // Whether the Expanded View's row shows. Held by the processor, so it stays while the editor closes and opens
    // again; it is in no session or Preset.
    bool isExpanded() const;
    void setExpanded (bool expanded);

    // What the Gate is doing now, as the graph's corner reads it: "Open", "Closed" (some gain reduction in Gate
    // mode), "Ducking" (some in Duck mode) or "Bypassed".
    juce::String stateText() const { return state; }

    plugkit::ui::LevelGraph& levelGraph() { return graph; }
    ThresholdLine& thresholdLine() { return threshold; }
    ControlSlab& controlSlab() { return slab; }
    plugkit::ui::GainReductionMeter& gainReductionMeter() { return reduction; }
    plugkit::ui::OutputMeter& outputMeter() { return output; }
    // The knob on the host parameter with this ID.
    staple::Knob& knob (const juce::String& parameterId);
    SegmentedSwitch& gateModeSwitch() { return gateMode; }
    SegmentedSwitch& detectionSourceSwitch() { return detectionSource; }
    staple::IconButton& lookaheadButton() { return lookaheadOn; }
    staple::IconButton& keyHighPassButton() { return keyHighPass; }
    staple::IconButton& keyLowPassButton() { return keyLowPass; }
    staple::IconButton& keyListenButton() { return keyListen; }
    staple::IconButton& expandButton() { return expand; }

    static constexpr int meterWidth = 44, gap = 12, buttonSize = 24, column = 78, heroColumn = 92, dividerSpace = 26, advancedGap = 18;
    // How far the graph runs down behind the slab's bell, into its own fading lower edge.
    static constexpr int graphUnderBell = 34;

private:
    // Dims Gate Ratio and Gate Knee in Duck, where they do nothing, follows Key Listen, and reads the Gate's state.
    void tick (double) override;
    LabelledKnob& addKnob (const juce::String& parameterId, const juce::String& label, float diameter);
    juce::RangedAudioParameter& parameter (const juce::String& id);
    void setUpToggle (staple::IconButton& button);
    // Where the Gate's state is drawn.
    juce::Rectangle<float> stateArea() const;

    PluginProcessor& processor;
    plugkit::ui::LevelHistory<LevelRecord> history;
    plugkit::ui::LevelGraph graph;
    ThresholdLine threshold;
    plugkit::ui::GainReductionMeter reduction;
    plugkit::ui::MeterLabel reductionLabel { "GR" };
    plugkit::ui::OutputMeter output;
    plugkit::ui::MeterLabel outputLabel { "Out" };
    ControlSlab slab;

    SegmentedSwitch gateMode, detectionSource;
    staple::IconButton keyHighPass { "Key High-Pass", staple::Icon::lowCut };
    staple::IconButton keyLowPass { "Key Low-Pass", staple::Icon::highCut };
    staple::IconButton keyListen { "Key Listen", staple::Icon::headphones };
    staple::IconButton lookaheadOn { "Gate Lookahead On", staple::Icon::power };
    staple::IconButton expand { "Expanded View", staple::Icon::chevronUp };
    std::unique_ptr<juce::ButtonParameterAttachment> keyHighPassAttachment, keyLowPassAttachment, lookaheadAttachment;
    std::vector<std::unique_ptr<LabelledKnob>> knobs;
    LabelledKnob *thresholdKnob = nullptr, *rangeKnob = nullptr, *ratioKnob = nullptr;
    LabelledKnob *attackKnob = nullptr, *holdKnob = nullptr, *releaseKnob = nullptr;
    LabelledKnob *highPassKnob = nullptr, *lowPassKnob = nullptr;
    LabelledKnob *kneeKnob = nullptr, *hysteresisKnob = nullptr, *lookaheadKnob = nullptr;
    juce::String state { "Open" };
};

} // namespace gate1
