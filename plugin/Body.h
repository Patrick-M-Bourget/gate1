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
#include "plugkit/ui/LevelGraph.h"
#include "plugkit/ui/LevelHistory.h"
#include "plugkit/ui/MeterLabel.h"
#include "plugkit/ui/OutputMeter.h"
#include "plugkit/ui/staple/controls/IconButton.h"
#include "plugkit/ui/staple/controls/Knob.h"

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

// A small knob on one host parameter for the advanced row: its name above, the knob, and its value under it in amber
// (or what text() says, where set: a trim reads the time it results in), or "Off" while off() says so (a filter or
// Lookahead switched off), the knob dimmed. The knob is named, titled and
// tooltipped with the parameter's name, as a test finds it.
class LabelledKnob final : public juce::Component
{
public:
    LabelledKnob (juce::RangedAudioParameter& parameter, const juce::String& label, float diameter);

    staple::Knob& knob() { return dial; }
    juce::String valueText() const;
    std::function<bool()> off;
    std::function<juce::String()> text;

    void resized() override;
    void paint (juce::Graphics& g) override;

    static constexpr int labelHeight = 16, valueHeight = 18, gap = 4;
    int idealHeight() const { return labelHeight + gap + dial.getIdealSize() + gap + valueHeight; }

private:
    juce::RangedAudioParameter& parameter;
    staple::Knob dial;
    juce::SliderParameterAttachment attachment;
    juce::String label;
};

// One of the main row's three controls: its title above, a large knob, its value under it in amber, and a line saying
// what it does, with words at the knob's two ends where they help ("Tight", "Natural").
class HeroControl final : public juce::Component
{
public:
    HeroControl (const juce::String& title, const juce::String& hint, float diameter);

    staple::Knob& knob() { return dial; }
    void setValueText (const juce::String& text);
    void setHint (const juce::String& text);
    void setEnds (const juce::String& low, const juce::String& high);
    juce::String valueText() const { return value; }
    juce::String hintText() const { return hint; }

    void resized() override;
    void paint (juce::Graphics& g) override;

    static constexpr int width = 156, titleHeight = 18, valueHeight = 20, hintHeight = 16, gap = 4;
    int idealHeight() const { return titleHeight + gap + dial.getIdealSize() + gap + valueHeight + hintHeight; }

private:
    staple::Knob dial;
    juce::String title, value, hint, lowEnd, highEnd;
    float diameter;
};

// A rounded text button, lit while on: "Show advanced", "Hide advanced".
class PillButton final : public juce::Button
{
public:
    explicit PillButton (const juce::String& name);
    void paintButton (juce::Graphics& g, bool highlighted, bool down) override;
    int idealWidth() const;
    static constexpr int height = 30;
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
    // An area the pill moves right of when the line passes through it (the Timing inset), in this component's
    // coordinates.
    void keepPillClearOf (juce::Rectangle<float> area) { clearOf = area; }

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
    juce::Rectangle<float> clearOf;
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


// Depth on the graph: from the Gate Threshold line, a drop as deep as Gate Range on the graph's dB scale, shaded, ending
// in a dashed line where the gaps land and a handle that drags it up and down (Shift for fine; down is deeper), one
// gesture, one undo step; a double-click sets it back to its default. The handle stands at handleInset from the
// graph's right edge, under the Gate Threshold line's own handle; a deeper drop than the graph shows stops at its
// bottom. It takes the mouse only on the handle and its label; a screen reader skips it, the Depth knob being the same
// control.
class DepthLine final : public juce::Component, private plugkit::ui::EditorTick::Client
{
public:
    DepthLine (PluginProcessor& processor, juce::RangedAudioParameter& range);
    ~DepthLine() override;

    // The handle's centre, or nothing while Gate Threshold is under the graph's scale.
    std::optional<juce::Point<float>> handleCentre() const;
    // The y where the gaps land, kept inside the graph.
    float floorY() const;

    void paint (juce::Graphics& g) override;
    bool hitTest (int x, int y) override;
    void mouseEnter (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

    static constexpr float handleInset = 64.0f, handleRadius = 7.0f, hitRadius = 11.0f;
    // How far above the graph's bottom the floor stops, so it stays clear of the graph's faded edge and the slab.
    static constexpr float lowestFromBottom = 44.0f;

private:
    void tick (double) override;
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;
    float yOf (double db) const;
    juce::Rectangle<float> labelBounds() const;

    PluginProcessor& processor;
    juce::RangedAudioParameter& parameter;
    juce::ParameterAttachment attachment;
    double thresholdDb = 0.0, rangeDb = 0.0;
    float dragStartDb = 0.0f;
    bool hovered = false, dragging = false;
};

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
    ThresholdLine& thresholdLine() { return threshold; }
    DepthLine& depthLine() { return depth; }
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
    DepthLine depth;
    ThresholdLine threshold;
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
