#include "Body.h"
#include "plugkit/ui/AssumedSampleRate.h"
#include "plugkit/ui/GateControls.h"
#include "plugkit/ui/staple/controls/ParseValue.h"

#include "Parameters.h"
#include "plugkit/ui/ValueText.h"
#include "plugkit/ui/staple/Fonts.h"
#include "plugkit/ui/staple/Help.h"
#include "plugkit/ui/staple/Layout.h"
#include "plugkit/ui/staple/LookAndFeel.h"
#include "plugkit/ui/staple/Painting.h"
#include "plugkit/ui/staple/Tokens.h"
#include "plugkit/ui/staple/controls/HandlePainting.h"

#include <algorithm>
#include <cmath>

namespace gate1
{

namespace size = staple::tokens::size;
namespace ids = parameters;
namespace controls = plugkit::ui::gate;

// ---- Readouts -------------------------------------------------------------------------------------------------

namespace valueText = plugkit::ui::valueText;

juce::String readoutText (const juce::String& id, double plain)
{
    if (id == ids::ratioId)
        return valueText::ratio (plain);
    if (id == ids::keyHighPassId || id == ids::keyLowPassId)
        return valueText::frequency (plain);
    if (id == ids::lookaheadId)
        return timeText (plain);
    if (id == ids::thresholdId)
        return valueText::signedDb (plain);
    if (id == ids::rangeId)
        return controls::depthText (plain);
    // Gate Knee and Hysteresis: amounts, never below zero.
    return valueText::signedDb (plain, { .plus = false });
}

juce::String timeText (double ms)
{
    return plugkit::ui::gate::timeText (ms);
}

// ---- The Timing inset's parts -----------------------------------------------------------------------------------

namespace
{
double partTime (const auto& timing, size_t index)
{
    return index == 0 ? timing.attackMs : index == 1 ? timing.holdMs : timing.releaseMs;
}

// The Timing inset's parts: Attack, Hold and Release, each on its trim, placed by the time the Gate uses now (Character
// plus the trim), a drag setting the trim that gives the time dragged to.
std::vector<staple::EnvelopeInset::Part> timingParts (PluginProcessor& processor)
{
    namespace ranges = parameterRanges;
    const auto travel = plugkit::ui::gate::timingTravel (ranges::attack.low, ranges::attack.high, ranges::hold.high,
                                                         ranges::release.low, ranges::release.high);
    auto& state = processor.parameterState();
    auto parts = plugkit::ui::gate::timingParts (*state.getParameter (ids::attackTrimId), *state.getParameter (ids::holdTrimId),
                                                 *state.getParameter (ids::releaseTrimId), travel);
    for (size_t i = 0; i < parts.size(); ++i)
    {
        parts[i].timeNow = [&processor, i] { return partTime (processor.heldSettings(), i); };
        parts[i].valueFor = [&processor, i] (double ms) { return trimFor (partTime (processor.heldUntrimmedTiming(), i), ms); };
    }
    return parts;
}
} // namespace

// ---- Body -----------------------------------------------------------------------------------------------------

Body::Body (PluginProcessor& p)
    : plugkit::ui::EditorTick::Client (static_cast<juce::Component&> (*this)),
      processor (p),
      history (*this, p),
      graph (history, &LevelRecord::inputDb, &LevelRecord::outputDb, &LevelRecord::gainReductionDb, p, p.globalBypassValue()),
      depth (parameter (ids::rangeId), parameter (ids::thresholdId)),
      close (parameter (ids::hysteresisId), parameter (ids::thresholdId), "Hysteresis"),
      threshold (parameter (ids::thresholdId)),
      timing (timingParts (p)),
      reduction (history, &LevelRecord::gainReductionDb, "Gate Gain Reduction", parameterRanges::range.high),
      output (p),
      detector (p.parameterState(), p.session().editHistory(), p.globalBypassValue(),
                parameter (ids::keyHighPassOnId), parameter (ids::keyHighPassId), parameter (ids::keyLowPassOnId),
                parameter (ids::keyLowPassId), parameter (ids::keyFilterSlopeId), p.keySpectrumCapacity(),
                [&p] (float* to, int n) { return p.readKeySpectrum (to, n); }, [&p] { p.skipKeySpectrum(); }),
      response (parameter (ids::ratioId), parameter (ids::kneeId), parameter (ids::gateModeId),
                [] (double v) { return readoutText (ids::ratioId, v); }),
      thresholdHero (parameter (ids::thresholdId), "Threshold", controls::wheelDiameter, controls::thresholdText),
      depthHero ("Depth", "How far the gaps between hits drop. Maximum depth cuts 90 dB.", controls::heroDiameter),
      depthAttachment (parameter (ids::rangeId), depthHero.knob())
{
    setName ("Body");
    // The graph first, then what is drawn over it: the Depth drop and the Hysteresis close line under the Gate Threshold
    // line, and the Timing inset.
    for (juce::Component* c : { static_cast<juce::Component*> (&graph), static_cast<juce::Component*> (&depth), static_cast<juce::Component*> (&close),
                                static_cast<juce::Component*> (&threshold), static_cast<juce::Component*> (&timing),
                                static_cast<juce::Component*> (&reduction), static_cast<juce::Component*> (&reductionLabel),
                                static_cast<juce::Component*> (&output), static_cast<juce::Component*> (&outputLabel),
                                static_cast<juce::Component*> (&slab),
                                static_cast<juce::Component*> (&response.hero), static_cast<juce::Component*> (&thresholdHero),
                                static_cast<juce::Component*> (&depthHero) })
        addAndMakeVisible (*c);
    // Expose the host parameter names to assistive technology.
    for (auto [hero, id] : { std::pair { &thresholdHero.knob(), ids::thresholdId }, std::pair { &depthHero.knob(), ids::rangeId } })
    {
        const auto name = parameter (id).getName (64);
        hero->setName (name);
        hero->setTitle (name);
    }

    // The Timing trims: each knob sits in the middle with no trim and reads the time the Gate uses.
    attackKnob = &addKnob (ids::attackTrimId, "Attack");

    releaseKnob = &addKnob (ids::releaseTrimId, "Release");
    const std::array times { attackKnob, static_cast<LabelledKnob*> (nullptr), releaseKnob };
    for (size_t i = 0; i < times.size(); ++i)
    {
        auto* k = times[i];
        if (! k) continue;
        k->text = [this, i] { return timeText (partTime (processor.heldSettings(), i)); };
        // Enter the displayed time just as if dragging the envelope handle. Host automation remains a trim.
        k->knob().typedValueHint = [] { return "Use ms or s"; };
        k->knob().parseTypedValue = [this, i] (const juce::String& text) -> std::optional<double> {
            const auto ms = staple::parseValue (text, "ms");
            if (! ms || *ms < 0.0) return {};
            return trimFor (partTime (processor.heldUntrimmedTiming(), i), *ms);
        };
        k->knob().setBipolar (true);
        k->knob().setDoubleClickReturnValue (true, 0.0);
        k->setHint ("Adjust the " + juce::String (plugkit::ui::gate::timingNames[i]).toLowerCase() + " time relative to Character.");
    }
    hold = std::make_unique<staple::ParameterRing> (releaseKnob->knob(), parameter (ids::holdTrimId), staple::ParameterRing::Fill::fromCentre);
    hold->textFromValueFunction = [this] (double) { return timeText (partTime (processor.heldSettings(), 1)); };
    hold->spokenValue = hold->textFromValueFunction;
    hold->parseTypedValue = [this] (const juce::String& text) -> std::optional<double> {
        const auto ms = staple::parseValue (text, "ms");
        if (! ms || *ms < 0) return {};
        return trimFor (partTime (processor.heldUntrimmedTiming(), 1), *ms);
    };
    detector.mount (*this);
    detector.change = [this] (bool filters) { detector.show (filters, { &graph, &depth, &close, &threshold, &timing }); };
    detector.change (false);
    // Hysteresis on Threshold's ring, hanging below its pointer.
    hysteresis = std::make_unique<staple::RangeRing> (thresholdHero.knob(), parameter (ids::hysteresisId).getName (64));
    hysteresisAttachment = std::make_unique<juce::SliderParameterAttachment> (parameter (ids::hysteresisId), *hysteresis);
    plugkit::ui::gate::configureRow ({ response.hero, thresholdHero, depthHero }, *hysteresis, parameter (ids::hysteresisId));
    plugkit::ui::gate::linkGuides (thresholdHero.knob(), depthHero.knob(), threshold, close, depth);
    detector.onListen = [&p] (bool held) { p.setKeyListen (held); };
    plugkit::ui::gate::configurePanel (panelControls());
    tick (0.0);
}

Body::~Body() = default;

void Body::visibilityChanged()
{
    if (! isShowing())
        detector.releaseListen();
}

juce::RangedAudioParameter& Body::parameter (const juce::String& id)
{
    auto* found = processor.parameterState().getParameter (id);
    jassert (found != nullptr);
    return *found;
}

LabelledKnob& Body::addKnob (const juce::String& parameterId, const juce::String& label)
{
    knobs.push_back (std::make_unique<LabelledKnob> (parameter (parameterId), label, plugkit::ui::gate::sideDiameter,
                                                     [parameterId] (double plain) { return readoutText (parameterId, plain); }));
    addAndMakeVisible (*knobs.back());
    return *knobs.back();
}

LabelledKnob& Body::sideKnob (const juce::String& parameterId)
{
    const auto name = parameter (parameterId).getName (64);
    for (auto& k : knobs)
        if (k->getName() == name)
            return *k;
    jassertfalse;
    return *knobs.front();
}

staple::Knob& Body::knob (const juce::String& parameterId)
{
    if (parameterId == ids::thresholdId)
        return thresholdHero.knob();
    if (parameterId == ids::rangeId)
        return depthHero.knob();
    if (parameterId == ids::ratioId) return response.hero.knob();
    return sideKnob (parameterId).knob();
}

plugkit::ui::gate::PanelControls Body::panelControls()
{
    return { slab, { response.hero, thresholdHero, depthHero }, *attackKnob, *releaseKnob, *hold };
}

void Body::tick (double)
{
    const auto settings = processor.heldSettings();

    // The main row's readings.
    depthHero.setValueText (readoutText (ids::rangeId, settings.rangeDb));

    attackKnob->repaint();
    releaseKnob->repaint();
    const bool missingKey = settings.detectionSource == plugkit::dynamics::DetectionSource::External && processor.getChannelCountOfBus (true, 1) == 0;
    const bool available = plugkit::ui::detector::updateAuditionAvailability (detector.listen, settings.globalBypass, missingKey);
    // Host bypass or a lost key can cancel a hold and recover between two UI ticks.
    // Clear the physical press too, so the next deliberate press is accepted.
    if (! available || ! settings.keyListen)
        detector.releaseListen();
    const bool listening = available && processor.keyListen();
    if (detector.listen.getToggleState() != listening)
        detector.listen.setToggleState (listening, juce::dontSendNotification);
    outputLabel.setKeyListen (output, listening);
}

void Body::resized()
{
    const auto area = getLocalBounds();
    plugkit::ui::gate::layOutPanel (panelControls(), area);
    const auto meters = plugkit::ui::gate::layOutGraph (area, slab, graph, threshold, close, depth, timing);
    detector.layout (graph.getBounds().withBottom (slab.getY()), timing);
    threshold.keepPillClearOf (threshold.getLocalArea (&timing, timing.getLocalBounds()).toFloat());
    reductionLabel.place (reduction, meters.reduction);
    outputLabel.place (output, meters.output);
}

} // namespace gate1
