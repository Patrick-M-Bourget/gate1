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
    if (id == ids::lookaheadId || id == ids::attackId || id == ids::holdId || id == ids::releaseId)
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
std::vector<staple::EnvelopeInset::Part> timingParts (PluginProcessor& processor)
{
    namespace ranges = parameterRanges;
    const auto travel = plugkit::ui::gate::timingTravel (ranges::attack.low, ranges::attack.high, ranges::hold.high,
                                                         ranges::release.low, ranges::release.high);
    auto& state = processor.parameterState();
    return controls::timingParts (*state.getParameter (ids::attackId), *state.getParameter (ids::holdId),
                                  *state.getParameter (ids::releaseId), travel);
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

    attackKnob = &addKnob (ids::attackId, "Attack");
    releaseKnob = &addKnob (ids::releaseId, "Release");
    hold = std::make_unique<staple::ParameterRing> (releaseKnob->knob(), parameter (ids::holdId));
    detector.mount (*this);
    detector.change = [this] (bool filters) { detector.show (filters, { &graph, &depth, &close, &threshold, &timing }); };
    detector.change (false);
    // Hysteresis on Threshold's ring, hanging below its pointer.
    hysteresis = std::make_unique<staple::RangeRing> (thresholdHero.knob(), parameter (ids::hysteresisId).getName (64));
    hysteresisAttachment = std::make_unique<juce::SliderParameterAttachment> (parameter (ids::hysteresisId), *hysteresis);
    plugkit::ui::gate::configureRow ({ response.hero, thresholdHero, depthHero }, *hysteresis, parameter (ids::hysteresisId));
    plugkit::ui::gate::linkGuides (thresholdHero.knob(), depthHero.knob(), threshold, close, depth);
    detector.onListen = [&p] (bool held) { p.setKeyListen (held); };
    // Follow the visual order in both views, skipping hidden or disabled controls.
    int order = 1;
    for (auto* control : std::initializer_list<juce::Component*> { &detector.views, &detector.listen, &detector.slope,
                                                                  &detector.display, &timing, &output })
        control->setExplicitFocusOrder (order++);
    plugkit::ui::gate::configurePanel (panelControls(), order);
    attackKnob->setHint ("Shorter Attack opens the gate or starts ducking faster. Use Lookahead to preserve the start of a hit in Gate mode.");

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

    namespace dynamics = plugkit::dynamics;
    const auto style = settings.gateMode == dynamics::GateMode::Duck ? dynamics::GateStyle::Classic : settings.style;
    if (displayedStyle != style)
    {
        displayedStyle = style;
        timing.riseAt = {};
        if (dynamics::finiteOpening (style))
            timing.riseAt = [style] (float t) { return static_cast<float> (1.0 - dynamics::openingResidual (style, 1.0 - t)); };
        timing.repaint();
        const auto memory = std::max (dynamics::GateSettings {}.levelHoldMs, dynamics::styleHoldMs (style));
        staple::setHelp (*hold, "The detector remembers peaks for " + timeText (memory)
                                + ". Hold adds time below the closing level before Release begins.", "Hold");
    }

    // The main row's readings.
    depthHero.setValueText (readoutText (ids::rangeId, settings.rangeDb));

    const bool missingKey = settings.detectionSource == plugkit::dynamics::DetectionSource::External && processor.getChannelCountOfBus (true, 1) == 0;
    const bool listening = plugkit::ui::detector::syncAudition (detector.listen, settings.globalBypass, missingKey, settings.keyListen);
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
