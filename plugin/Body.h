#pragma once

// gate1's editor body, laid out as eq1's is: the Level and Gain Reduction Graph fills the window, with the Gain
// Reduction and Output meters at its right, and the controls sit on one floating slab at the bottom centre, its bell
// rising into the graph's fading lower edge.
//
// Up front, only what someone new to gates needs: Gate Threshold,
// Depth (Gate Range) and Character (Gate Character: Gate Attack, Gate Hold and Gate Release together, Tight to Natural,
// along the Gate Source's path, on which every Factory Preset is a point). The Gate Source itself is the footer's Source selector. The gate is also set on the graph, as comp1's display
// sets its compressor: Gate Threshold is a line dragged up and down, Depth a handle under it whose drop shows how far
// the gaps go down, and the Timing inset in the graph's corner draws the Gate opening and closing, with a handle each
// for the Gate's attack, hold and release. Gate Mode, picked once per use, sits in the graph's top-left corner. As every
// plugin in the suite (plugkit's one label system, eq1's): each knob has its name under it, its value shows in its Knob
// Readout while the pointer is over it or it is dragged (a double-click there types one, a double-click on the knob
// resets it), and what it does shows in the help strip under the footer (staple::setHelp). The graph's values (the
// Threshold pill, the Depth caption, the Timing inset's times) show only while hovered or dragged.
//
// The footer's Advanced (plugkit-ui's FooterAdvanced) opens the advanced row above the main row, every other control
// in three groups: Timing (the trims Gate Attack Trim, Gate Hold Trim and Gate Release Trim, each nudging its time up
// or down from wherever Character sets it and reading the time that results), Key filter (the key's Low cut and High
// cut with their switches, Key Listen, Detection Source and Key Filter Slope, 12, 24 or 48 dB/oct for both cuts) and
// Detection (Gate Ratio, Gate Knee, Gate Lookahead with its switch). Hysteresis is on Threshold's ring (Pat, 2026-12-14:
// multi-function knobs, as eq1's band Gain with its range): plugkit's RangeRing hanging below the Threshold pointer, how
// far under it the gate closes. Closed, the slab floats centred under
// the graph around the main row alone; open, it runs the body's width, the advanced row's groups spread evenly across
// it (staple::spreadEvenly) and the main row staying centred and put.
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
#include "plugkit/ui/staple/controls/HeroRow.h"
#include "plugkit/ui/staple/controls/Knob.h"
#include "plugkit/ui/staple/controls/LabelledKnob.h"
#include "plugkit/ui/staple/controls/ParameterRing.h"
#include "plugkit/ui/staple/controls/RangeRing.h"
#include "plugkit/ui/staple/controls/SegmentedSwitch.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

namespace gate1
{

// A parameter's value as the controls read it, in eq1's style through plugkit-ui's ValueText: "2.5 ms", "120 ms",
// "1.50 kHz", "−40.0 dB", "6.0 dB", "∞:1" (an infinite Gate Ratio) or "2:1".
juce::String readoutText (const juce::String& parameterId, double plain);
// A time as the Timing controls read it, ValueText's time: "2.5 ms", "40 ms", "1.20 s"; under a millisecond to two
// decimals ("0.05 ms"), as Gate Attack goes down to 0.01 ms.
juce::String timeText (double ms);
// Character's reading: "Tight", "Fairly tight", "Balanced", "Fairly natural" or "Natural".
juce::String characterText (double character);

// The suite's control row, as every plugin draws it (plugkit's staple/controls): an advanced-row knob reading its
// value with readoutText, the main row's three hero controls, Gate Mode's and Key Filter Slope's switches, and the
// slab they sit on.
using staple::ControlSlab;
using staple::HeroControl;
using staple::LabelledKnob;
using staple::SegmentedSwitch;

// The Timing inset, in the graph's top-left corner under Gate Mode: the Gate opening and closing as a shape, rising
// over its attack, held open over its hold once the sound falls under Gate Threshold, and falling over its release, in
// three equal parts, each part's handle placed along it by that time (as a time knob would turn: log for attack and
// release). Each part is named under it, and reads its time there while its handle is hovered or dragged. Dragging a handle left and right moves that time, by its trim from where Character sets it (Shift for
// fine), one gesture, one undo step, stopping where the trim does; a double-click takes the trim off. Only the handles take the mouse, so a press anywhere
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
    // is saved with the session as its view, in no Preset. The footer's Advanced sets it.
    bool isExpanded() const;
    void setExpanded (bool expanded);
    // After the advanced row opens or closes, by setExpanded or a restored session: the footer's Advanced shows it.
    std::function<void (bool expanded)> onExpandedChange;

    plugkit::ui::LevelGraph& levelGraph() { return graph; }
    // plugkit's Threshold Line and Depth Line (Depth is Gate Range), over the graph.
    plugkit::ui::ThresholdLine& thresholdLine() { return threshold; }
    plugkit::ui::DepthLine& depthLine() { return depth; }
    plugkit::ui::CloseLine& closeLine() { return close; }
    TimingInset& timingInset() { return timing; }
    ControlSlab& controlSlab() { return slab; }
    plugkit::ui::GainReductionMeter& gainReductionMeter() { return reduction; }
    plugkit::ui::OutputMeter& outputMeter() { return output; }
    HeroControl& thresholdControl() { return thresholdHero; }
    HeroControl& depthControl() { return depthHero; }
    HeroControl& characterControl() { return characterHero; }
    // The main row's three knobs, laid out by plugkit's HeroRow on staple::mainPanel's columns.
    staple::HeroRow& mainRow() { return heroRow; }
    // Hysteresis, on Threshold's ring.
    staple::RangeRing& hysteresisRing() { return *hysteresis; }
    // Gate Knee, on Gate Ratio's ring in the Detection group.
    staple::ParameterRing& kneeRing() { return *knee; }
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

    // The layout's numbers are plugkit's (staple::tokens::layout): the meters' width, the gap, the advanced row's
    // knob column, the gap between its groups, its gap above the main row and its caption line. A switch beside a
    // knob in the advanced row is gate1's own, as plugkit has no token for it.
    static constexpr int buttonSize = 24;
    // How far above the graph's bottom the Depth floor stops, so it stays clear of that edge and the slab.
    static constexpr float depthFloorFromBottom = 44.0f;

private:
    // Reads Character, dims what does nothing (Gate Ratio and Gate Knee in Duck, a filter or Lookahead switched
    // off), and follows Key Listen.
    void tick (double) override;
    LabelledKnob& addKnob (const juce::String& parameterId, const juce::String& label);
    juce::RangedAudioParameter& parameter (const juce::String& id);
    void setUpToggle (staple::IconButton& button);
    // The advanced row's groups, for their captions: name and area.
    std::vector<std::pair<juce::String, juce::Rectangle<int>>> groups;

    PluginProcessor& processor;
    plugkit::ui::LevelHistory<LevelRecord> history;
    plugkit::ui::LevelGraph graph;
    plugkit::ui::DepthLine depth;
    plugkit::ui::CloseLine close;
    plugkit::ui::ThresholdLine threshold;
    TimingInset timing;
    plugkit::ui::GainReductionMeter reduction;
    plugkit::ui::MeterLabel reductionLabel { "GR" };
    plugkit::ui::OutputMeter output;
    plugkit::ui::MeterLabel outputLabel { "Out" };
    ControlSlab slab;

    SegmentedSwitch gateMode, detectionSource, keyFilterSlope;
    HeroControl thresholdHero, depthHero, characterHero;
    staple::HeroRow heroRow;
    juce::SliderParameterAttachment thresholdAttachment, depthAttachment, characterAttachment;
    staple::IconButton keyHighPass { "Key High-Pass", staple::Icon::lowCut };
    staple::IconButton keyLowPass { "Key Low-Pass", staple::Icon::highCut };
    staple::IconButton keyListen { "Key Listen", staple::Icon::headphones };
    staple::IconButton lookaheadOn { "Gate Lookahead On", staple::Icon::power };
    std::unique_ptr<juce::ButtonParameterAttachment> keyHighPassAttachment, keyLowPassAttachment, lookaheadAttachment;
    std::vector<std::unique_ptr<LabelledKnob>> knobs;
    LabelledKnob *attackKnob = nullptr, *holdKnob = nullptr, *releaseKnob = nullptr;
    LabelledKnob *highPassKnob = nullptr, *lowPassKnob = nullptr;
    LabelledKnob *ratioKnob = nullptr, *lookaheadKnob = nullptr;
    std::unique_ptr<staple::ParameterRing> knee;
    std::unique_ptr<staple::RangeRing> hysteresis;
    std::unique_ptr<juce::SliderParameterAttachment> hysteresisAttachment;
    // The advanced row as last laid out, to tell when a restored session opens or closes it.
    bool expandedShown = false;
};

} // namespace gate1
