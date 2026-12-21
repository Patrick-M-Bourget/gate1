#pragma once

// The level graph, meters and interactive timing inset sit above one shared
// Gate panel. Timing, the three main controls and detection stay accessible
// in both modes. Threshold carries Hysteresis and Ratio carries Knee.

#include "PluginProcessor.h"
#include "plugkit/ui/EditorTick.h"
#include "plugkit/ui/GainReductionMeter.h"
#include "plugkit/ui/GateControls.h"
#include "plugkit/ui/LevelGraph.h"
#include "plugkit/ui/LevelHistory.h"
#include "plugkit/ui/MeterLabel.h"
#include "plugkit/ui/OutputMeter.h"
#include "plugkit/ui/staple/controls/IconButton.h"
#include "plugkit/ui/staple/controls/ControlStrip.h"
#include "plugkit/ui/staple/controls/EnvelopeInset.h"
#include "plugkit/ui/staple/controls/HeroControl.h"
#include "plugkit/ui/staple/controls/Wheel.h"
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

using staple::ControlStrip;
using staple::HeroControl;
using staple::LabelledKnob;
using staple::SegmentedSwitch;

class Body final : public juce::Component, private plugkit::ui::EditorTick::Client
{
public:
    explicit Body (PluginProcessor& processor);
    ~Body() override;

    void resized() override;
    void visibilityChanged() override;

    plugkit::ui::LevelGraph& levelGraph() { return graph; }
    // plugkit's Threshold Line and Depth Line (Depth is Gate Range), over the graph.
    plugkit::ui::ThresholdLine& thresholdLine() { return threshold; }
    plugkit::ui::DepthLine& depthLine() { return depth; }
    plugkit::ui::CloseLine& closeLine() { return close; }
    // The Timing inset, in the graph's top-left corner (plugkit's EnvelopeInset): the Gate's Attack, Hold
    // and Release, each handle dragging its trim from where Character sets it.
    staple::EnvelopeInset& timingInset() { return timing; }
    ControlStrip& controlStrip() { return slab; }
    plugkit::ui::GainReductionMeter& gainReductionMeter() { return reduction; }
    plugkit::ui::OutputMeter& outputMeter() { return output; }
    staple::Wheel& thresholdControl() { return thresholdHero; }
    HeroControl& depthControl() { return depthHero; }
    HeroControl& ratioControl() { return response.hero; }
    // Hysteresis, on Threshold's ring.
    staple::RangeRing& hysteresisRing() { return *hysteresis; }
    // Gate Knee, on Gate Ratio's ring.
    staple::ParameterRing& kneeRing() { return response.knee; }
    // The knob on the host parameter with this ID: Gate Threshold's, Gate Range's and Gate Ratio's are the main
    // row's.
    staple::Knob& knob (const juce::String& parameterId);
    LabelledKnob& sideKnob (const juce::String& parameterId);
    SegmentedSwitch& keyFilterSlopeSwitch() { return detector.slope; }
    juce::Button& keyHighPassButton() { return detector.low.face(); }
    juce::Button& keyLowPassButton() { return detector.high.face(); }
    staple::IconButton& keyListenButton() { return detector.listen; }
    staple::ParameterRing& holdRing() { return *hold; }
    SegmentedSwitch& views() { return detector.views; }

    // How far above the graph's bottom the Depth floor stops, so it stays clear of that edge and the slab.
    static constexpr float depthFloorFromBottom = plugkit::ui::gate::depthFloorFromBottom;

private:
    // Follow Character, effective envelope times and Key Listen.
    void tick (double) override;
    LabelledKnob& addKnob (const juce::String& parameterId, const juce::String& label);
    juce::RangedAudioParameter& parameter (const juce::String& id);
    plugkit::ui::gate::PanelControls panelControls();

    PluginProcessor& processor;
    plugkit::ui::LevelHistory<LevelRecord> history;
    plugkit::ui::LevelGraph graph;
    plugkit::ui::DepthLine depth;
    plugkit::ui::CloseLine close;
    plugkit::ui::ThresholdLine threshold;
    staple::EnvelopeInset timing;
    plugkit::ui::GainReductionMeter reduction;
    plugkit::ui::MeterLabel reductionLabel { "GR" };
    plugkit::ui::OutputMeter output;
    plugkit::ui::MeterLabel outputLabel { "Out" };
    ControlStrip slab;

    plugkit::ui::gate::DetectorControls detector;
    plugkit::ui::gate::Response response;
    staple::Wheel thresholdHero;
    HeroControl depthHero;
    juce::SliderParameterAttachment depthAttachment;
    std::vector<std::unique_ptr<LabelledKnob>> knobs;
    LabelledKnob *attackKnob = nullptr, *releaseKnob = nullptr;
    std::unique_ptr<staple::ParameterRing> hold;
    std::unique_ptr<staple::RangeRing> hysteresis;
    std::unique_ptr<juce::SliderParameterAttachment> hysteresisAttachment;
};

} // namespace gate1
