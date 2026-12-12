#pragma once

// gate1's editor body, laid out as eq1's is: the Level and Gain Reduction Graph fills the window, with the Gain
// Reduction and Output meters at its right, and the controls sit on one floating slab at the bottom centre, its bell
// rising into the graph's fading lower edge.
//
// Up front, only what someone new to gates needs, each with its value and a line saying what it does: Gate Threshold,
// Depth (Gate Range) and Character (Gate Character: Gate Attack, Gate Hold and Gate Release together, Tight to Natural,
// along the Gate Source's path, on which every Factory Preset is a point). The Gate Source itself is the footer's chip. The gate is also set on the graph, as comp1's display
// sets its compressor: Gate Threshold is a line dragged up and down, Depth a handle under it whose drop shows how far
// the gaps go down, and the Timing inset in the graph's corner draws the Gate opening and closing, with a handle each
// for the Gate's attack, hold and release. Gate Mode, picked once per use, sits in the graph's top-left corner
// beside the Gate's state.
//
// "Show advanced" opens the advanced row above the main row, every other control in three groups: Timing (the trims
// Gate Attack Trim, Gate Hold Trim and Gate Release Trim, each nudging its time up or down from wherever Character
// sets it and reading the time that results), Key filter (the key's Low cut and High cut with their switches, Key
// Listen, Detection Source and Key Filter Slope, 12, 24 or 48 dB/oct for both cuts) and Detection (Gate Ratio, Gate Knee, Hysteresis, Gate Lookahead with its switch).
// Character keeps its meaning whatever the trims do: it never reads anything but where it sits. Whether the advanced
// row is open is saved with the session, so a project reopens as it was left.

#include "PluginProcessor.h"
#include "plugkit/ui/EditorTick.h"
#include "plugkit/ui/GainReductionMeter.h"
#include "plugkit/ui/ThresholdLine.h"
#include "plugkit/ui/LevelGraph.h"
#include "plugkit/ui/LevelHistory.h"
#include "plugkit/ui/MeterLabel.h"
#include "plugkit/ui/OutputMeter.h"
#include "plugkit/ui/staple/controls/IconButton.h"
#include "plugkit/ui/staple/controls/ControlSlab.h"
#include "plugkit/ui/staple/controls/HeroControl.h"
#include "plugkit/ui/staple/controls/Knob.h"
#include "plugkit/ui/staple/controls/LabelledKnob.h"
#include "plugkit/ui/staple/controls/PillButton.h"
#include "plugkit/ui/staple/controls/SegmentedSwitch.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

namespace gate1
{

// A parameter's value as the controls read it: "1.0 ms", "120 ms", "1.5 kHz", "-40 dB", "Full" (an infinite Gate
// Ratio) or "2.0:1".
juce::String readoutText (const juce::String& parameterId, double plain);
// A time as the Timing controls read it: "0.05 ms", "40 ms".
juce::String timeText (double ms);
// Character's reading: "Tight", "Fairly tight", "Balanced", "Fairly natural" or "Natural".
juce::String characterText (double character);

// The suite's control row, as every plugin draws it (plugkit's staple/controls): an advanced-row knob reading its
// value with readoutText, the main row's three hero controls, the Show advanced pill, Gate Mode's and Key Filter
// Slope's switches, and the slab they sit on.
using staple::ControlSlab;
using staple::HeroControl;
using staple::LabelledKnob;
using staple::PillButton;
using staple::SegmentedSwitch;

// A hero control's column in the main row.
constexpr int heroWidth = 156;

// The Timing inset, in the graph's top-left corner under Gate Mode: the Gate opening and closing as a shape, rising
// over its attack, held open over its hold once the sound falls under Gate Threshold, and falling over its release, in
// three equal parts, each part's handle placed along it by that time (as a time knob would turn: log for attack and
// release). Dragging a handle left and right moves that time, by its trim from where Character sets it (Shift for
// fine), one gesture, one undo step, stopping where the trim does; a double-click takes the trim off. Each part is captioned with its name and value. Only the handles take the mouse, so a press anywhere
// else passes through to the graph; a screen reader skips it, the advanced row's knobs being the same controls.
class TimingInset final : public juce::Component, private plugkit::ui::EditorTick::Client
{
public:
    enum class Handle
    {
        attack,
        hold,
        release,
    };

    explicit TimingInset (PluginProcessor& processor);
    ~TimingInset() override;

    juce::Point<float> handleCentre (Handle which) const;
    juce::Rectangle<float> plotArea() const;

    void paint (juce::Graphics& g) override;
    bool hitTest (int x, int y) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

    static constexpr int width = 312, height = 118;
    static constexpr float handleRadius = 6.0f, hitRadius = 10.0f;

private:
    void tick (double) override;
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;
    std::optional<Handle> handleAt (juce::Point<float> p) const;
    juce::RangedAudioParameter& parameterOf (Handle which) const;
    // The times the Gate uses now, and where each sits along its part (0 to 1).
    std::array<double, 3> times() const;
    static float positionOf (size_t which, double ms);
    static double timeAt (size_t which, float position);

    PluginProcessor& processor;
    std::array<juce::RangedAudioParameter*, 3> parameters; // the trims
    std::array<float, 3> shown {};                         // each time's position along its part, as drawn
    std::array<double, 3> shownMs {};
    std::optional<Handle> hovered, dragging;
    float dragFrom = 0.0f;
};

class Body final : public juce::Component, private plugkit::ui::EditorTick::Client
{
public:
    explicit Body (PluginProcessor& processor);
    ~Body() override;

    void resized() override;
    void paintOverChildren (juce::Graphics& g) override;

    // Whether the advanced row shows. Held by the processor, so it stays while the editor closes and opens again; it
    // is in no session or Preset.
    bool isExpanded() const;
    void setExpanded (bool expanded);

    // What the Gate is doing now, as the graph's corner reads it: "Open", "Closed" (some gain reduction in Gate
    // mode), "Ducking" (some in Duck mode) or "Bypassed".
    juce::String stateText() const { return state; }

    plugkit::ui::LevelGraph& levelGraph() { return graph; }
    // plugkit's Threshold Line and Depth Line (Depth is Gate Range), over the graph.
    plugkit::ui::ThresholdLine& thresholdLine() { return threshold; }
    plugkit::ui::DepthLine& depthLine() { return depth; }
    TimingInset& timingInset() { return timing; }
    ControlSlab& controlSlab() { return slab; }
    plugkit::ui::GainReductionMeter& gainReductionMeter() { return reduction; }
    plugkit::ui::OutputMeter& outputMeter() { return output; }
    HeroControl& thresholdControl() { return thresholdHero; }
    HeroControl& depthControl() { return depthHero; }
    HeroControl& characterControl() { return characterHero; }
    // The knob on the host parameter with this ID: Gate Threshold's, Gate Range's and Gate Character's are the main
    // row's.
    staple::Knob& knob (const juce::String& parameterId);
    LabelledKnob& advancedKnob (const juce::String& parameterId);
    SegmentedSwitch& gateModeSwitch() { return gateMode; }
    SegmentedSwitch& detectionSourceSwitch() { return detectionSource; }
    SegmentedSwitch& keyFilterSlopeSwitch() { return keyFilterSlope; }
    staple::IconButton& lookaheadButton() { return lookaheadOn; }
    staple::IconButton& keyHighPassButton() { return keyHighPass; }
    staple::IconButton& keyLowPassButton() { return keyLowPass; }
    staple::IconButton& keyListenButton() { return keyListen; }
    PillButton& expandButton() { return expand; }

    static constexpr int meterWidth = 44, gap = 12, buttonSize = 24, column = 84, groupGap = 34, advancedGap = 22,
                         captionHeight = 22, sideColumn = 168;
    // How far the graph runs down behind the slab's bell, into its own fading lower edge.
    static constexpr int graphUnderBell = 34;
    // How far above the graph's bottom the Depth floor stops, so it stays clear of that edge and the slab.
    static constexpr float depthFloorFromBottom = 44.0f;

private:
    // Reads Character, dims what does nothing (Gate Ratio and Gate Knee in Duck, a filter or Lookahead switched
    // off), follows Key Listen, and reads the Gate's state.
    void tick (double) override;
    LabelledKnob& addKnob (const juce::String& parameterId, const juce::String& label);
    juce::RangedAudioParameter& parameter (const juce::String& id);
    void setUpToggle (staple::IconButton& button);
    // Where the Gate's state is drawn.
    juce::Rectangle<float> stateArea() const;
    // The advanced row's groups, for their captions: name and area.
    std::vector<std::pair<juce::String, juce::Rectangle<int>>> groups;

    PluginProcessor& processor;
    plugkit::ui::LevelHistory<LevelRecord> history;
    plugkit::ui::LevelGraph graph;
    plugkit::ui::DepthLine depth;
    plugkit::ui::ThresholdLine threshold;
    TimingInset timing;
    plugkit::ui::GainReductionMeter reduction;
    plugkit::ui::MeterLabel reductionLabel { "GR" };
    plugkit::ui::OutputMeter output;
    plugkit::ui::MeterLabel outputLabel { "Out" };
    ControlSlab slab;

    SegmentedSwitch gateMode, detectionSource, keyFilterSlope;
    HeroControl thresholdHero, depthHero, characterHero;
    juce::SliderParameterAttachment thresholdAttachment, depthAttachment, characterAttachment;
    PillButton expand { "Show advanced" };
    staple::IconButton keyHighPass { "Key High-Pass", staple::Icon::lowCut };
    staple::IconButton keyLowPass { "Key Low-Pass", staple::Icon::highCut };
    staple::IconButton keyListen { "Key Listen", staple::Icon::headphones };
    staple::IconButton lookaheadOn { "Gate Lookahead On", staple::Icon::power };
    std::unique_ptr<juce::ButtonParameterAttachment> keyHighPassAttachment, keyLowPassAttachment, lookaheadAttachment;
    std::vector<std::unique_ptr<LabelledKnob>> knobs;
    LabelledKnob *attackKnob = nullptr, *holdKnob = nullptr, *releaseKnob = nullptr;
    LabelledKnob *highPassKnob = nullptr, *lowPassKnob = nullptr;
    LabelledKnob *ratioKnob = nullptr, *kneeKnob = nullptr, *hysteresisKnob = nullptr, *lookaheadKnob = nullptr;
    juce::String state { "Open" };
};

} // namespace gate1
