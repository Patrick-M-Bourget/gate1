#include "Body.h"
#include "plugkit/ui/GateControls.h"
#include "plugkit/ui/staple/controls/ParseValue.h"

#include "Parameters.h"
#include "plugkit/ui/TimeEffectView.h"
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

namespace colour = staple::tokens::colour;
namespace size = staple::tokens::size;
namespace layout = staple::tokens::layout;
namespace ids = parameters;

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
        return valueText::signedDb (-plain);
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
constexpr std::array<const char*, 3> timingNames { "Attack", "Hold", "Release" };
constexpr std::array<const char*, 3> trimIds { ids::attackTrimId, ids::holdTrimId, ids::releaseTrimId };

// How each time travels along its part: as a time knob turns, log for attack and release, Hold given its low end.
const std::array<juce::NormalisableRange<double>, 3>& timeTravel()
{
    namespace ranges = parameterRanges;
    static const std::array<juce::NormalisableRange<double>, 3> travel = [] {
        return plugkit::ui::gate::timingTravel (ranges::attack.low, ranges::attack.high, ranges::hold.high,
                                                ranges::release.low, ranges::release.high);
    }();
    return travel;
}

double partTime (const auto& timing, size_t index)
{
    return index == 0 ? timing.attackMs : index == 1 ? timing.holdMs : timing.releaseMs;
}

// The Timing inset's parts: Attack, Hold and Release, each on its trim, placed by the time the Gate uses now (Character
// plus the trim), a drag setting the trim that gives the time dragged to.
std::vector<staple::EnvelopeInset::Part> timingParts (PluginProcessor& processor)
{
    using Part = staple::EnvelopeInset::Part;
    constexpr std::array kinds { Part::Kind::rise, Part::Kind::hold, Part::Kind::fall };
    std::vector<Part> parts;
    for (size_t i = 0; i < timingNames.size(); ++i)
    {
        auto* trim = processor.parameterState().getParameter (trimIds[i]);
        jassert (trim != nullptr);
        const auto timeOf = [i] (const auto& t) { return partTime (t, i); };
        parts.push_back ({ .name = timingNames[i],
                           .parameter = trim,
                           .kind = kinds[i],
                           .positionOf = [i] (double ms)
                           {
                               const auto& travel = timeTravel()[i];
                               return static_cast<float> (travel.convertTo0to1 (travel.snapToLegalValue (ms)));
                           },
                           .timeAt = [i] (float position)
                           { return timeTravel()[i].convertFrom0to1 (juce::jlimit (0.0, 1.0, static_cast<double> (position))); },
                           .timeNow = [&processor, timeOf] { return timeOf (processor.heldSettings()); },
                           .valueFor = [&processor, timeOf] (double ms) { return trimFor (timeOf (processor.heldUntrimmedTiming()), ms); },
                           .text = [] (double ms) { return timeText (ms); } });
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
      gateMode (parameter (ids::gateModeId)),
      keyFilterSlope (parameter (ids::keyFilterSlopeId)),
      thresholdHero ("Threshold", "The gate opens when the sound gets louder than this.", staple::tokens::knob::gain),
      depthHero ("Depth", "How far the gaps between hits drop. Full depth is silence.", staple::tokens::knob::frequency),
      characterHero ("Character", "How fast it opens and closes, from Tight to Natural, for the Source you picked.", staple::tokens::knob::q),
      thresholdAttachment (parameter (ids::thresholdId), thresholdHero.knob()),
      depthAttachment (parameter (ids::rangeId), depthHero.knob()),
      characterAttachment (parameter (ids::characterId), characterHero.knob())
{
    setName ("Body");
    // The graph first, then what is drawn over it: the Depth drop and the Hysteresis close line under the Gate Threshold
    // line, and the Timing inset.
    for (juce::Component* c : { static_cast<juce::Component*> (&graph), static_cast<juce::Component*> (&depth), static_cast<juce::Component*> (&close),
                                static_cast<juce::Component*> (&threshold), static_cast<juce::Component*> (&timing),
                                static_cast<juce::Component*> (&reduction), static_cast<juce::Component*> (&reductionLabel),
                                static_cast<juce::Component*> (&output), static_cast<juce::Component*> (&outputLabel),
                                static_cast<juce::Component*> (&slab), static_cast<juce::Component*> (&gateMode),
                                static_cast<juce::Component*> (&keyFilterSlope),
                                static_cast<juce::Component*> (&heroRow) })
        addAndMakeVisible (*c);
    // The lines on the graph are the knobs' controls again, so a screen reader and Tab skip them, as they always have.
    for (plugkit::ui::KeyboardSlider* line : { static_cast<plugkit::ui::KeyboardSlider*> (&threshold), static_cast<plugkit::ui::KeyboardSlider*> (&depth),
                                               static_cast<plugkit::ui::KeyboardSlider*> (&close) })
    {
        line->setAccessible (false);
        line->setWantsKeyboardFocus (false);
    }
    staple::setHelp (threshold, "Drag up or down. Sound under this line is turned down; higher gates more.", "Gate Threshold");
    staple::setHelp (depth, "Drag down for deeper gaps between hits; full depth is silence.", "Depth");
    staple::setHelp (close, "Drag down so the gate closes further under the threshold and doesn't chatter.", "Hysteresis");

    // Expose the host parameter names to assistive technology.
    for (auto [hero, id] : { std::pair { &thresholdHero, ids::thresholdId }, std::pair { &depthHero, ids::rangeId } })
    {
        const auto name = parameter (id).getName (64);
        hero->knob().setName (name);
        hero->knob().setTitle (name);
    }
    auto& character = characterHero.knob();
    character.setName ("Gate Character");
    character.setTitle ("Gate Character");
    character.setDoubleClickReturnValue (true, defaultCharacter);

    // The Timing trims: each knob sits in the middle with no trim and reads the time the Gate uses.
    attackKnob = &addKnob (ids::attackTrimId, "Attack");
    holdKnob = &addKnob (ids::holdTrimId, "Hold");
    releaseKnob = &addKnob (ids::releaseTrimId, "Release");
    const std::array times { attackKnob, holdKnob, releaseKnob };
    for (size_t i = 0; i < times.size(); ++i)
    {
        auto* k = times[i];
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
        k->setHint ("Adjust the " + juce::String (timingNames[i]).toLowerCase() + " time relative to Character.");
    }
    highPassKnob = &addKnob (ids::keyHighPassId, "Low cut");
    lowPassKnob = &addKnob (ids::keyLowPassId, "High cut");
    ratioKnob = &addKnob (ids::ratioId, "Ratio");
    lookaheadKnob = &addKnob (ids::lookaheadId, "Lookahead");
    highPassKnob->off = [this] { return ! processor.heldSettings().keyHighPassOn; };
    lowPassKnob->off = [this] { return ! processor.heldSettings().keyLowPassOn; };
    lookaheadKnob->off = [this] { return ! processor.heldSettings().lookaheadOn; };
    // What each control does, in the help strip under the footer (staple::setHelp): the knobs' hints, and the
    // switches' and buttons' lines below. Nothing in the body pops up a tooltip of its own.
    highPassKnob->setHint ("Cuts lows from what the gate listens to. You still hear them.");
    lowPassKnob->setHint ("Cuts highs from what the gate listens to. You still hear them.");
    ratioKnob->setHint (juce::String::fromUTF8 ("How hard it turns the gaps down. \xe2\x88\x9e:1 is a hard gate. Does nothing in Duck."));
    // Gate Knee on Gate Ratio's ring, filled from the sweep's start: one knob for how hard and how soft the gate's edge is.
    knee = std::make_unique<staple::ParameterRing> (ratioKnob->knob(), parameter (ids::kneeId));
    knee->textFromValueFunction = [] (double plain) { return readoutText (ids::kneeId, plain); };
    knee->spokenValue = knee->textFromValueFunction;
    staple::setHelp (*knee, "Knee, on Ratio's ring: softens the edge at the threshold.", "Knee");
    // Hysteresis on Threshold's ring, hanging below its pointer.
    hysteresis = std::make_unique<staple::RangeRing> (thresholdHero.knob(), parameter (ids::hysteresisId).getName (64));
    hysteresisAttachment = std::make_unique<juce::SliderParameterAttachment> (parameter (ids::hysteresisId), *hysteresis);
    plugkit::ui::gate::configureRow (heroRow, characterHero, thresholdHero, depthHero, *hysteresis, parameter (ids::hysteresisId));
    plugkit::ui::gate::linkGuides (thresholdHero.knob(), depthHero.knob(), threshold, close, depth);
    lookaheadKnob->setHint ("Opens a little early so the first hit isn't cut. Adds latency.");

    for (auto* button : { &keyHighPass, &keyLowPass, &keyListen, &lookaheadOn })
        setUpToggle (*button);
    staple::setHelp (keyHighPass, "Turns the low cut on what the gate listens to on or off.", "Low cut");
    staple::setHelp (keyLowPass, "Turns the high cut on what the gate listens to on or off.", "High cut");
    staple::setHelp (keyListen, "Hear what the gate is listening to.", "Key Listen");
    staple::setHelp (lookaheadOn, "Turns Lookahead on or off. On adds latency.", "Lookahead");
    staple::setHelp (gateMode, "Gate cuts the gaps. Duck turns the sound down while the key plays.", "Gate Mode");
    staple::setHelp (keyFilterSlope, "How steep the key filters cut.", "Slope");
    keyHighPassAttachment = std::make_unique<juce::ButtonParameterAttachment> (parameter (ids::keyHighPassOnId), keyHighPass);
    keyLowPassAttachment = std::make_unique<juce::ButtonParameterAttachment> (parameter (ids::keyLowPassOnId), keyLowPass);
    lookaheadAttachment = std::make_unique<juce::ButtonParameterAttachment> (parameter (ids::lookaheadOnId), lookaheadOn);
    keyListen.setToggleState (processor.keyListen(), juce::dontSendNotification);
    keyListen.onClick = [this] { processor.setKeyListen (keyListen.getToggleState()); };

    for (auto* label : { &timingTitle, &detectorTitle, &slopeUnit })
        addAndMakeVisible (*label);
    plugkit::ui::gate::configurePanel (panelControls());
    tick (0.0);
}

Body::~Body() = default;

void Body::setUpToggle (staple::IconButton& button)
{
    button.setClickingTogglesState (true);
    button.setTitle (button.getName());
    button.setLitColour (colour::curveMain);
    addAndMakeVisible (button);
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
    if (parameterId == ids::characterId)
        return characterHero.knob();
    return sideKnob (parameterId).knob();
}

plugkit::ui::gate::PanelControls Body::panelControls()
{
    return { slab, heroRow, gateMode, *attackKnob, *holdKnob, *releaseKnob, *lookaheadKnob, *ratioKnob, *highPassKnob,
             *lowPassKnob, *knee, lookaheadOn, keyHighPass, keyLowPass, keyListen, keyFilterSlope, timingTitle, detectorTitle, slopeUnit };
}

void Body::tick (double)
{
    const auto settings = processor.heldSettings();
    const bool gating = settings.gateMode == plugkit::dynamics::GateMode::Gate;

    // The main row's readings.
    thresholdHero.setValueText (readoutText (ids::thresholdId, settings.thresholdDb));
    depthHero.setValueText (readoutText (ids::rangeId, settings.rangeDb));
    characterHero.setValueText (plugkit::ui::gate::characterText (processor.heldCharacter()));

    // Dim what does nothing now: Gate Ratio and Gate Knee (its ring) in Duck, a filter or Lookahead switched off.
    const auto dim = [] (LabelledKnob* k, bool live) {
        if (k->knob().isEnabled() != live)
            k->knob().setEnabled (live);
        k->repaint();
    };
    dim (ratioKnob, gating);
    if (knee->isEnabled() != gating)
        knee->setEnabled (gating);
    dim (highPassKnob, settings.keyHighPassOn);
    dim (lowPassKnob, settings.keyLowPassOn);
    dim (lookaheadKnob, settings.lookaheadOn);
    for (auto* k : { attackKnob, holdKnob, releaseKnob })
        k->repaint();

    if (keyListen.getToggleState() != settings.keyListen)
        keyListen.setToggleState (settings.keyListen, juce::dontSendNotification);
}

void Body::resized()
{
    const auto area = getLocalBounds();
    plugkit::ui::gate::layOutPanel (panelControls(), area);
    const auto slabBounds = slab.getBounds();
    constexpr int gap = layout::gap;

    // The graph and its meters above, running down behind the bell into the graph's fading lower edge.
    auto top = area.withBottom (ControlSlab::displayBottom (slabBounds));
    auto meters = top.removeFromRight (2 * layout::meterWidth + gap).withTrimmedBottom (ControlSlab::underBell + ControlSlab::bell);
    const auto placeMeter = [&meters] (juce::Component& meter, juce::Component& label) {
        auto columnArea = meters.removeFromLeft (layout::meterWidth);
        label.setBounds (columnArea.removeFromBottom (plugkit::ui::MeterLabel::lineHeight));
        meter.setBounds (columnArea);
    };
    placeMeter (reduction, reductionLabel);
    meters.removeFromLeft (gap);
    placeMeter (output, outputLabel);
    top.removeFromRight (gap);
    graph.setBounds (top);
    // The Gate Threshold line, the Depth drop and the Hysteresis close line take the graph's scale, so they cover exactly
    // the graph.
    threshold.setBounds (top);
    depth.setBounds (top);
    close.setBounds (top);
    using plugkit::ui::TimeEffectView;
    timing.setBounds (top.getX() + TimeEffectView::switchLeft, top.getY() + TimeEffectView::switchTop,
                      timing.idealWidth(), staple::EnvelopeInset::height);
    threshold.keepPillClearOf (threshold.getLocalArea (this, timing.getBounds()).toFloat());
    // The Depth floor stays clear of the graph's faded lower edge and the slab's bell.
    depth.keepFloorAbove (depthFloorFromBottom);
}

} // namespace gate1
