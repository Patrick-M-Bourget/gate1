#include "Body.h"

#include "Parameters.h"
#include "plugkit/ui/TimeEffectView.h"
#include "plugkit/ui/ValueText.h"
#include "plugkit/ui/staple/Fonts.h"
#include "plugkit/ui/staple/Help.h"
#include "plugkit/ui/staple/Layout.h"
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
    // Gate Attack runs down to 0.01 ms, which a tenth of a millisecond would read as nothing.
    return valueText::time (ms, ms < 0.95 ? valueText::TimeDecimals { .belowTenMs = 2 } : valueText::TimeDecimals {});
}

juce::String characterText (double c)
{
    return c < 0.2 ? "Tight" : c < 0.4 ? "Fairly tight" : c < 0.6 ? "Balanced" : c < 0.8 ? "Fairly natural" : "Natural";
}

// ---- TimingInset ----------------------------------------------------------------------------------------------

namespace
{
constexpr std::array<const char*, 3> timingNames { "Attack", "Hold", "Release" };
constexpr std::array<const char*, 3> trimIds { ids::attackTrimId, ids::holdTrimId, ids::releaseTrimId };
constexpr float insetPadding = 12.0f, captionBlock = 30.0f;

// How each time travels along its part: as a time knob turns, log for attack and release, Hold given its low end.
const std::array<juce::NormalisableRange<double>, 3>& timeTravel()
{
    namespace ranges = parameterRanges;
    static const std::array<juce::NormalisableRange<double>, 3> travel = [] {
        juce::NormalisableRange<double> hold { ranges::hold.low, ranges::hold.high };
        hold.setSkewForCentre (50.0);
        const auto logOf = [] (ParameterRange range) {
            return juce::NormalisableRange<double> { range.low, range.high,
                                                     [] (double start, double end, double share) { return start * std::pow (end / start, share); },
                                                     [] (double start, double end, double value) { return std::log (value / start) / std::log (end / start); } };
        };
        return std::array { logOf (ranges::attack), hold, logOf (ranges::release) };
    }();
    return travel;
}
} // namespace

TimingInset::TimingInset (PluginProcessor& p)
    : plugkit::ui::EditorTick::Client (static_cast<juce::Component&> (*this)), processor (p)
{
    setName ("Timing Inset");
    for (size_t i = 0; i < parameters.size(); ++i)
    {
        parameters[i] = processor.parameterState().getParameter (trimIds[i]);
        jassert (parameters[i] != nullptr);
    }
    shownMs = times();
    for (size_t i = 0; i < shown.size(); ++i)
        shown[i] = positionOf (i, shownMs[i]);
}

std::array<double, 3> TimingInset::times() const
{
    const auto settings = processor.heldSettings();
    return { settings.attackMs, settings.holdMs, settings.releaseMs };
}

float TimingInset::positionOf (size_t which, double ms)
{
    const auto& travel = timeTravel()[which];
    return static_cast<float> (travel.convertTo0to1 (travel.snapToLegalValue (ms)));
}

double TimingInset::timeAt (size_t which, float position)
{
    return timeTravel()[which].convertFrom0to1 (juce::jlimit (0.0, 1.0, static_cast<double> (position)));
}

TimingInset::~TimingInset() = default;

juce::RangedAudioParameter& TimingInset::parameterOf (Handle which) const { return *parameters[static_cast<size_t> (which)]; }

juce::Rectangle<float> TimingInset::plotArea() const
{
    return getLocalBounds().toFloat().reduced (insetPadding).withTrimmedTop (4.0f).withTrimmedBottom (captionBlock);
}

juce::Point<float> TimingInset::handleCentre (Handle which) const
{
    // Three equal parts. Attack's handle ends the rise, Hold's ends the hold, Release's ends the fall.
    const auto plot = plotArea();
    const float third = plot.getWidth() / 3.0f;
    const auto at = [this] (Handle h) { return juce::jlimit (0.0f, 1.0f, shown[static_cast<size_t> (h)]); };
    switch (which)
    {
        case Handle::attack:
            return { plot.getX() + std::max (0.04f, at (Handle::attack)) * third, plot.getY() };
        case Handle::hold:
            return { plot.getX() + third + std::max (0.02f, at (Handle::hold)) * third, plot.getY() };
        case Handle::release:
            return { plot.getX() + 2.0f * third + std::max (0.04f, at (Handle::release)) * third, plot.getBottom() };
    }
    return {};
}

void TimingInset::tick (double)
{
    if (dragging)
        return;
    const auto now = times();
    if (now == shownMs)
        return;
    shownMs = now;
    for (size_t i = 0; i < shown.size(); ++i)
        shown[i] = positionOf (i, shownMs[i]);
    repaint();
}

void TimingInset::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat().reduced (0.5f);
    // A raised card floating on the graph, with no outline (Pat, Dec 13: no rectangular outlines on a visualizer).
    g.setColour (colour::raised.withAlpha (0.9f));
    g.fillRoundedRectangle (bounds, size::r3);

    const auto plot = plotArea();
    const float third = plot.getWidth() / 3.0f;

    // The thirds' guides: where the sound falls under Gate Threshold (the Hold starts) and where the Hold may end.
    const float dashes[] = { 3.0f, 3.0f };
    for (int i = 1; i < 3; ++i)
    {
        juce::Path guide;
        const float x = plot.getX() + static_cast<float> (i) * third;
        guide.startNewSubPath (x, plot.getY());
        guide.lineTo (x, plot.getBottom());
        juce::Path dashed;
        juce::PathStrokeType (1.0f).createDashedStroke (dashed, guide, dashes, 2);
        g.setColour (colour::line3);
        g.fillPath (dashed);
    }
    g.setColour (colour::line2);
    g.fillRect (juce::Rectangle<float> (plot.getX(), plot.getBottom() - 0.5f, plot.getWidth(), 1.0f));

    // The Gate opening and closing: up over Gate Attack, open while the sound is loud, held over Gate Hold, down over
    // Gate Release.
    const auto attack = handleCentre (Handle::attack);
    const auto hold = handleCentre (Handle::hold);
    const auto release = handleCentre (Handle::release);
    juce::Path shape;
    shape.startNewSubPath (plot.getX(), plot.getBottom());
    shape.lineTo (attack);
    shape.lineTo (hold);
    shape.lineTo (release);
    juce::Path filled (shape);
    filled.lineTo (plot.getX(), plot.getBottom());
    filled.closeSubPath();
    g.setGradientFill (juce::ColourGradient (colour::curveMain.withAlpha (0.32f), 0.0f, plot.getY(), colour::curveMain.withAlpha (0.04f), 0.0f,
                                             plot.getBottom(), false));
    g.fillPath (filled);
    g.setColour (colour::curveMain);
    g.strokePath (shape, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // Each part's name under it, and its time under that only while its handle is hovered or dragged, as every value
    // on a graph in the suite (plugkit's design-system/components/Handles).
    for (size_t i = 0; i < 3; ++i)
    {
        const auto which = static_cast<Handle> (i);
        const juce::Rectangle<float> caption { plot.getX() + static_cast<float> (i) * third, plot.getBottom() + 6.0f, third, 13.0f };
        const bool lit = hovered == which || dragging == which;
        g.setFont (staple::readoutLabelFont());
        g.setColour (lit ? colour::text1 : staple::tokens::readout::label);
        g.drawText (timingNames[i], caption, juce::Justification::centred, false);
        if (! lit)
            continue;
        g.setFont (staple::readoutValueFont());
        g.setColour (staple::tokens::readout::value);
        g.drawText (timeText (shownMs[i]), caption.translated (0.0f, 13.0f), juce::Justification::centred, false);
    }

    for (size_t i = 0; i < 3; ++i)
    {
        const auto which = static_cast<Handle> (i);
        staple::handles::paint (g, handleCentre (which), { handleRadius, dragging == which, hovered == which, 1.0f });
    }
}

std::optional<TimingInset::Handle> TimingInset::handleAt (juce::Point<float> p) const
{
    std::optional<Handle> nearest;
    float best = hitRadius;
    for (auto which : { Handle::attack, Handle::hold, Handle::release })
    {
        const float d = p.getDistanceFrom (handleCentre (which));
        if (d <= best)
        {
            best = d;
            nearest = which;
        }
    }
    return nearest;
}

bool TimingInset::hitTest (int x, int y) { return handleAt ({ static_cast<float> (x), static_cast<float> (y) }).has_value(); }

void TimingInset::mouseMove (const juce::MouseEvent& e)
{
    const auto now = handleAt (e.position);
    if (now != hovered)
    {
        hovered = now;
        setMouseCursor (now ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
        repaint();
    }
}

void TimingInset::mouseExit (const juce::MouseEvent&)
{
    hovered.reset();
    repaint();
}

void TimingInset::mouseDown (const juce::MouseEvent& e)
{
    dragging = handleAt (e.position);
    if (! dragging)
        return;
    dragFrom = shown[static_cast<size_t> (*dragging)];
    parameterOf (*dragging).beginChangeGesture();
    repaint();
}

void TimingInset::mouseDrag (const juce::MouseEvent& e)
{
    if (! dragging)
        return;
    // Across one part is the time's whole travel; the handle follows the pointer until the trim runs out.
    const auto which = static_cast<size_t> (*dragging);
    const float third = plotArea().getWidth() / 3.0f;
    const float scale = e.mods.isShiftDown() ? 0.25f : 1.0f;
    const float position = juce::jlimit (0.0f, 1.0f, dragFrom + static_cast<float> (e.getDistanceFromDragStartX()) / third * scale);
    const auto base = processor.heldUntrimmedTiming();
    const std::array baseMs { base.attackMs, base.holdMs, base.releaseMs };
    const double trim = trimFor (baseMs[which], timeAt (which, position));
    auto& p = parameterOf (*dragging);
    p.setValueNotifyingHost (p.convertTo0to1 (static_cast<float> (trim)));
    shownMs = times();
    shown[which] = positionOf (which, shownMs[which]);
    repaint();
}

void TimingInset::mouseUp (const juce::MouseEvent&)
{
    if (! dragging)
        return;
    parameterOf (*dragging).endChangeGesture();
    dragging.reset();
    tick (0.0);
    repaint();
}

void TimingInset::mouseDoubleClick (const juce::MouseEvent& e)
{
    const auto which = handleAt (e.position);
    if (! which)
        return;
    auto& p = parameterOf (*which);
    p.beginChangeGesture();
    p.setValueNotifyingHost (p.getDefaultValue());
    p.endChangeGesture();
}

std::unique_ptr<juce::AccessibilityHandler> TimingInset::createAccessibilityHandler()
{
    return createIgnoredAccessibilityHandler (*this);
}

// ---- Body -----------------------------------------------------------------------------------------------------

namespace
{
constexpr float smallKnob = 46.0f;
// The Key and Slope labels' height, over their switches: a small knob's name's.
constexpr int keyLabelHeight = LabelledKnob::labelHeight;
} // namespace

Body::Body (PluginProcessor& p)
    : plugkit::ui::EditorTick::Client (static_cast<juce::Component&> (*this)),
      processor (p),
      history (*this, p),
      graph (history, &LevelRecord::inputDb, &LevelRecord::outputDb, &LevelRecord::gainReductionDb, p, p.globalBypassValue()),
      depth (parameter (ids::rangeId), parameter (ids::thresholdId)),
      close (parameter (ids::hysteresisId), parameter (ids::thresholdId), "Hysteresis"),
      threshold (parameter (ids::thresholdId)),
      timing (p),
      reduction (history, &LevelRecord::gainReductionDb, "Gate Gain Reduction", parameterRanges::range.high),
      output (p),
      gateMode (parameter (ids::gateModeId)),
      detectionSource (parameter (ids::detectionSourceId)),
      keyFilterSlope (parameter (ids::keyFilterSlopeId)),
      thresholdHero ("Threshold", "The gate opens when the sound gets louder than this.", staple::tokens::knob::gain),
      depthHero ("Depth", "How far the gaps between hits drop. Full depth is silence.", staple::tokens::knob::gain),
      characterHero ("Character", "How fast it opens and closes, from Tight to Natural, for the Source you picked.", staple::tokens::knob::gain),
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
                                static_cast<juce::Component*> (&detectionSource), static_cast<juce::Component*> (&keyFilterSlope),
                                static_cast<juce::Component*> (&heroRow) })
        addAndMakeVisible (*c);
    // The main row is plugkit's HeroRow (no slide-out panels in gate1 yet), so the slab is as wide as its three knobs.
    for (auto* hero : { &thresholdHero, &depthHero, &characterHero })
        heroRow.add (*hero);
    // The lines on the graph are the knobs' controls again, so a screen reader and Tab skip them, as they always have.
    for (plugkit::ui::KeyboardSlider* line : { static_cast<plugkit::ui::KeyboardSlider*> (&threshold), static_cast<plugkit::ui::KeyboardSlider*> (&depth),
                                               static_cast<plugkit::ui::KeyboardSlider*> (&close) })
    {
        line->setAccessible (false);
        line->setWantsKeyboardFocus (false);
    }

    // The main row's knobs carry their parameters' names, as the advanced row's do, so a screen reader and a test find
    // them by it.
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
    character.textFromValueFunction = [] (double v) { return characterText (v); };
    characterHero.setEnds ("Tight", "Natural");

    // The Timing trims: each knob sits in the middle with no trim and reads the time the Gate uses.
    attackKnob = &addKnob (ids::attackTrimId, "Attack");
    holdKnob = &addKnob (ids::holdTrimId, "Hold");
    releaseKnob = &addKnob (ids::releaseTrimId, "Release");
    attackKnob->text = [this] { return timeText (processor.heldSettings().attackMs); };
    holdKnob->text = [this] { return timeText (processor.heldSettings().holdMs); };
    releaseKnob->text = [this] { return timeText (processor.heldSettings().releaseMs); };
    for (auto [k, what] : { std::pair { attackKnob, "attack" }, std::pair { holdKnob, "hold" }, std::pair { releaseKnob, "release" } })
    {
        k->knob().setBipolar (true);
        k->knob().setDoubleClickReturnValue (true, 0.0);
        k->setHint (juce::String ("Nudges the ") + what + " faster or slower from where Character sets it.");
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
    ratioKnob->addAndMakeVisible (*knee);
    // Hysteresis on Threshold's ring, hanging below its pointer.
    hysteresis = std::make_unique<staple::RangeRing> (thresholdHero.knob(), parameter (ids::hysteresisId).getName (64));
    hysteresisAttachment = std::make_unique<juce::SliderParameterAttachment> (parameter (ids::hysteresisId), *hysteresis);
    hysteresis->describe (parameter (ids::hysteresisId));
    hysteresis->textFromValueFunction = [] (double plain) { return readoutText (ids::hysteresisId, plain); };
    hysteresis->spokenValue = hysteresis->textFromValueFunction;
    hysteresis->setDoubleClickReturnValue (true, parameter (ids::hysteresisId).convertFrom0to1 (parameter (ids::hysteresisId).getDefaultValue()));
    hysteresis->setPlacement (staple::RangeRing::Placement::belowValue);
    hysteresis->setLane (staple::ParameterRing::lane, staple::ParameterRing::offset);
    hysteresis->setActive (true);
    thresholdHero.addRing (*hysteresis);
    staple::setHelp (*hysteresis, "Hysteresis, on Threshold's ring and the dashed line under Threshold on the graph: it closes this far under the threshold, so it doesn't chatter.", "Hysteresis");
    lookaheadKnob->setHint ("Opens a little early so the first hit isn't cut. Adds latency.");

    for (auto* button : { &keyHighPass, &keyLowPass, &keyListen, &lookaheadOn })
        setUpToggle (*button);
    staple::setHelp (keyHighPass, "Turns the low cut on what the gate listens to on or off.", "Low cut");
    staple::setHelp (keyLowPass, "Turns the high cut on what the gate listens to on or off.", "High cut");
    staple::setHelp (keyListen, "Hear what the gate is listening to.", "Key Listen");
    staple::setHelp (lookaheadOn, "Turns Lookahead on or off. On adds latency.", "Lookahead");
    staple::setHelp (gateMode, "Gate cuts the gaps. Duck turns the sound down while the key plays.", "Gate Mode");
    staple::setHelp (detectionSource, "Listen to this track, or to a sidechain from your DAW.", "Key");
    staple::setHelp (keyFilterSlope, "How steep the key filters cut.", "Slope");
    keyHighPassAttachment = std::make_unique<juce::ButtonParameterAttachment> (parameter (ids::keyHighPassOnId), keyHighPass);
    keyLowPassAttachment = std::make_unique<juce::ButtonParameterAttachment> (parameter (ids::keyLowPassOnId), keyLowPass);
    lookaheadAttachment = std::make_unique<juce::ButtonParameterAttachment> (parameter (ids::lookaheadOnId), lookaheadOn);
    keyListen.setToggleState (processor.keyListen(), juce::dontSendNotification);
    keyListen.onClick = [this] { processor.setKeyListen (keyListen.getToggleState()); };
    keyListen.setLitColour (colour::curveMain);

    // Tab goes as the eye does: Gate Mode, the main row left to right, then the advanced row (the footer's Advanced,
    // which opens it, is the footer's).
    int order = 0;
    // The HeroRow orders its own knobs inside it, left to right.
    for (juce::Component* c : { static_cast<juce::Component*> (&gateMode), static_cast<juce::Component*> (&heroRow),
                                static_cast<juce::Component*> (&attackKnob->knob()),
                                static_cast<juce::Component*> (&holdKnob->knob()), static_cast<juce::Component*> (&releaseKnob->knob()),
                                static_cast<juce::Component*> (&keyHighPass), static_cast<juce::Component*> (&highPassKnob->knob()),
                                static_cast<juce::Component*> (&keyLowPass), static_cast<juce::Component*> (&lowPassKnob->knob()),
                                static_cast<juce::Component*> (&keyListen), static_cast<juce::Component*> (&detectionSource),
                                static_cast<juce::Component*> (&keyFilterSlope),
                                static_cast<juce::Component*> (&ratioKnob->knob()), static_cast<juce::Component*> (knee.get()),
                                static_cast<juce::Component*> (&lookaheadOn),
                                static_cast<juce::Component*> (&lookaheadKnob->knob()) })
        c->setExplicitFocusOrder (++order);

    setExpanded (processor.expandedView());
    tick (0.0);
}

Body::~Body() = default;

void Body::setUpToggle (staple::IconButton& button)
{
    button.setClickingTogglesState (true);
    button.setTitle (button.getName());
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
    knobs.push_back (std::make_unique<LabelledKnob> (parameter (parameterId), label, smallKnob,
                                                     [parameterId] (double plain) { return readoutText (parameterId, plain); }));
    addAndMakeVisible (*knobs.back());
    return *knobs.back();
}

LabelledKnob& Body::advancedKnob (const juce::String& parameterId)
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
    return advancedKnob (parameterId).knob();
}

bool Body::isExpanded() const { return processor.expandedView(); }

void Body::setExpanded (bool expanded)
{
    processor.setExpandedView (expanded);
    expandedShown = expanded;
    for (juce::Component* c : { static_cast<juce::Component*> (&detectionSource), static_cast<juce::Component*> (&keyFilterSlope),
                                static_cast<juce::Component*> (&keyHighPass), static_cast<juce::Component*> (&keyLowPass),
                                static_cast<juce::Component*> (&keyListen),
                                static_cast<juce::Component*> (&lookaheadOn) })
        c->setVisible (expanded);
    for (auto& k : knobs)
        k->setVisible (expanded);
    resized();
    repaint();
    if (onExpandedChange)
        onExpandedChange (expanded);
}

void Body::tick (double)
{
    // A restored session can open or close the advanced row.
    if (expandedShown != processor.expandedView())
        setExpanded (processor.expandedView());
    const auto settings = processor.heldSettings();
    const bool gating = settings.gateMode == plugkit::dynamics::GateMode::Gate;

    // The main row's readings.
    thresholdHero.setValueText (readoutText (ids::thresholdId, settings.thresholdDb));
    depthHero.setValueText (readoutText (ids::rangeId, settings.rangeDb));
    characterHero.setValueText (characterText (processor.heldCharacter()));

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

void Body::paintOverChildren (juce::Graphics& g)
{
    if (! isExpanded())
        return;
    // The advanced row's group captions.
    g.setFont (staple::captionFont());
    g.setColour (colour::curveMain);
    for (const auto& [name, r] : groups)
        g.drawText (name.toUpperCase(), r.withHeight (layout::captionHeight), juce::Justification::centredLeft, false);
    // Detection Source's and Key Filter Slope's names, each under its switch as a knob's is under it (paintKnobName).
    for (auto [name, control] : { std::pair { "Key", &detectionSource }, std::pair { "Slope", &keyFilterSlope } })
        staple::paintKnobName (g, { name }, juce::Rectangle<int> (control->getX(), control->getBottom() + LabelledKnob::gap, control->getWidth(), keyLabelHeight));
}

void Body::resized()
{
    auto area = getLocalBounds();
    const bool expanded = isExpanded();
    const int mainHeight = heroRow.idealHeight();
    const int smallRow = attackKnob->idealHeight();
    const int column = layout::controlColumn, groupGap = layout::groupGap, gap = layout::gap;

    // The main row: Threshold, Depth and Character, on plugkit's main panel row with no side controls. The slab around
    // it is staple::mainPanel::slabWidth wide, the content inside its side padding this.
    const int heroes = heroRow.idealWidth();
    const int mainWidth = staple::mainPanel::slabWidth (0, heroes, 0) - 2 * ControlSlab::paddingSide;
    // The advanced row's groups at their natural widths: Timing; Key filter (Low cut, High cut, Listen, then the Key
    // and Slope switches in one column); Detection.
    const int switchColumn = std::max (detectionSource.idealWidth(), keyFilterSlope.idealWidth());
    const int timingWidth = 3 * column;
    const int keyWidth = 2 * (buttonSize + column) + buttonSize + gap + switchColumn;
    const int detectionWidth = column + buttonSize + column;
    const std::vector<int> groupWidths { timingWidth, keyWidth, detectionWidth };
    const int advancedWidth = timingWidth + keyWidth + detectionWidth + 2 * groupGap;
    // eq1's floating shape (plugkit's standard): the slab floats centred around the main row, never the window's width;
    // open, it grows up over the graph and only as much wider as the advanced row needs.
    const int contentWidth = expanded ? std::max (mainWidth, advancedWidth) : mainWidth;
    const int advancedHeight = expanded ? layout::captionHeight + smallRow + layout::advancedGap : 0;
    const auto slabBounds = ControlSlab::floatingBounds (area, contentWidth, advancedHeight + mainHeight);
    slab.setBounds (slabBounds);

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
    // Gate Mode, chosen once per use, in the graph's top-left corner, and the Timing
    // inset under it, at a time effect's View Switch's inset (TimeEffectView's switchLeft and switchTop).
    using plugkit::ui::TimeEffectView;
    gateMode.setBounds (top.getX() + TimeEffectView::switchLeft, top.getY() + TimeEffectView::switchTop, gateMode.idealWidth(),
                        SegmentedSwitch::height);
    timing.setBounds (gateMode.getX(), gateMode.getBottom() + 10, TimingInset::width, TimingInset::height);
    threshold.keepPillClearOf (threshold.getLocalArea (this, timing.getBounds()).toFloat());
    // The Depth floor stays clear of the graph's faded lower edge and the slab's bell.
    depth.keepFloorAbove (depthFloorFromBottom);

    auto content = ControlSlab::contentArea (slabBounds);
    std::vector<juce::Rectangle<int>> dividers;
    const auto toSlab = [&slabBounds] (juce::Rectangle<int> r) { return r - slabBounds.getPosition(); };
    groups.clear();

    if (expanded)
    {
        auto advanced = content.removeFromTop (advancedHeight).withTrimmedBottom (layout::advancedGap);
        // The groups keep their widths; the spare width goes equally between them and at the row's two ends.
        if (advanced.getWidth() < advancedWidth)
            advanced = advanced.withSizeKeepingCentre (advancedWidth, advanced.getHeight());
        const auto lefts = staple::spreadEvenly (advanced.getWidth(), groupWidths, groupGap);
        const auto captionArea = advanced.removeFromTop (layout::captionHeight);
        auto row = advanced;
        // A switch beside a knob lines up with the knob's face.
        const auto faceY = [&row, this] { return row.getY() + attackKnob->knob().getIdealSize() / 2; };
        const auto place = [&row, column] (LabelledKnob* k) { k->setBounds (row.removeFromLeft (column).withHeight (k->idealHeight())); };
        const auto placeButton = [&] (juce::Component& b) {
            b.setBounds (juce::Rectangle<int> (buttonSize, buttonSize).withCentre ({ row.getX() + buttonSize / 2, faceY() }));
            row.removeFromLeft (buttonSize);
        };
        // Group i starts at its spread-out left edge, under its caption; a hairline divides it from the one before,
        // midway across the space between them.
        const auto group = [&] (size_t i, const juce::String& name) {
            const int left = advanced.getX() + lefts[i];
            if (i > 0)
            {
                const int x = (row.getX() + left) / 2;
                dividers.push_back (toSlab ({ x, captionArea.getY(), 1, layout::captionHeight + row.getHeight() }));
            }
            row.setLeft (left);
            groups.emplace_back (name, juce::Rectangle<int> (left, captionArea.getY(), groupWidths[i], layout::captionHeight));
        };

        group (0, "Timing");
        for (auto* k : { attackKnob, holdKnob, releaseKnob })
            place (k);
        group (1, "Key filter");
        placeButton (keyHighPass);
        place (highPassKnob);
        placeButton (keyLowPass);
        place (lowPassKnob);
        placeButton (keyListen);
        row.removeFromLeft (gap);
        // One column: the key's source with its name under it, and Key Filter Slope with its own on the knobs' names'
        // line, the two filling the knobs' height.
        {
            const auto columnArea = row.removeFromLeft (switchColumn).withHeight (smallRow);
            const auto centred = [&columnArea] (int w, int y) {
                return juce::Rectangle<int> (w, SegmentedSwitch::height).withPosition (columnArea.getCentreX() - w / 2, columnArea.getY() + y);
            };
            const int slopeTop = attackKnob->labelTop() - LabelledKnob::gap - SegmentedSwitch::height;
            detectionSource.setBounds (centred (detectionSource.idealWidth(), std::max (0, slopeTop - keyLabelHeight - LabelledKnob::gap - SegmentedSwitch::height - 2)));
            keyFilterSlope.setBounds (centred (keyFilterSlope.idealWidth(), slopeTop));
        }
        group (2, "Detection");
        place (ratioKnob);
        // Knee's ring lies over Ratio's knob, inside Ratio's own component, so it shows and hides with it.
        knee->setBounds (ratioKnob->knob().getBounds());
        placeButton (lookaheadOn);
        place (lookaheadKnob);

        // A hairline between the advanced row and the main row.
        dividers.push_back (toSlab ({ content.getX(), content.getY() - layout::advancedGap / 2, content.getWidth(), 1 }));
    }

    // The main row, centred on the slab (plugkit's main panel row, no side controls).
    const auto row = staple::mainPanel::layOut (content, 0, heroes, 0, heroRow.faceCentreY(), 0);
    heroRow.setBounds (row.heroes.withHeight (mainHeight));

    slab.setDividers (std::move (dividers));
}

} // namespace gate1
