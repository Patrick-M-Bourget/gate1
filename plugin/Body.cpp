#include "Body.h"

#include "Parameters.h"
#include "plugkit/ui/staple/Fonts.h"
#include "plugkit/ui/staple/Painting.h"
#include "plugkit/ui/staple/Tokens.h"

#include <algorithm>
#include <cmath>

namespace gate1
{

namespace colour = staple::tokens::colour;
namespace size = staple::tokens::size;

// ---- LabelledKnob ----------------------------------------------------------------------------------------------

LabelledKnob::LabelledKnob (juce::RangedAudioParameter& parameter, const juce::String& text, float diameter)
    : dial (diameter, parameter.getName (64)), attachment (parameter, dial), label (text)
{
    setName (parameter.getName (64));
    dial.setTitle (parameter.getName (64));
    dial.setTooltip (parameter.getName (64));
    dial.setArcColour (colour::curveMain);
    addAndMakeVisible (dial);
}

void LabelledKnob::resized()
{
    // The face at the bottom of the space above the label, so labels of every knob size share one baseline.
    auto area = getLocalBounds();
    area.removeFromBottom (labelHeight + labelGap);
    const int side = dial.getIdealSize();
    dial.setBounds (area.removeFromBottom (side).withSizeKeepingCentre (side, side));
}

void LabelledKnob::paint (juce::Graphics& g)
{
    g.setColour (isEnabled() && dial.isEnabled() ? colour::text3 : colour::text3.withMultipliedAlpha (0.45f));
    g.setFont (staple::labelFont().withExtraKerningFactor (size::capsTracking));
    g.drawText (label.toUpperCase(), getLocalBounds().removeFromBottom (labelHeight), juce::Justification::centred, false);
}

// ---- SegmentedSwitch ------------------------------------------------------------------------------------------

namespace
{
juce::Font segmentFont() { return staple::font (size::fs3, staple::Weight::semiBold); }
constexpr int segmentPadding = 14;
} // namespace

class SegmentedSwitch::Segment final : public juce::Button
{
public:
    explicit Segment (const juce::String& choiceText) : juce::Button (choiceText)
    {
        setTitle (choiceText);
        setToggleable (true);
        setWantsKeyboardFocus (true);
    }

    void paintButton (juce::Graphics& g, bool highlighted, bool) override
    {
        const bool on = getToggleState();
        g.setColour (on ? colour::text1 : (highlighted ? colour::text2 : colour::text3));
        g.setFont (segmentFont());
        g.drawText (getName(), getLocalBounds(), juce::Justification::centred, false);
        if (hasKeyboardFocus (false))
        {
            g.setColour (colour::curveMain.withAlpha (0.6f));
            g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (1.5f), 5.0f, 1.0f);
        }
    }
};

SegmentedSwitch::SegmentedSwitch (juce::RangedAudioParameter& parameter)
    : attachment (parameter, [this] (float value) { show (value); })
{
    setName (parameter.getName (64));
    setTitle (parameter.getName (64));
    setFocusContainerType (FocusContainerType::focusContainer);
    const auto choices = parameter.getAllValueStrings();
    for (int i = 0; i < choices.size(); ++i)
    {
        segments.push_back (std::make_unique<Segment> (choices[i]));
        auto& s = *segments.back();
        s.setTooltip (parameter.getName (64) + ": " + choices[i]);
        s.onClick = [this, i] {
            attachment.setValueAsCompleteGesture (static_cast<float> (i));
            show (static_cast<float> (i));
        };
        addAndMakeVisible (s);
    }
    attachment.sendInitialUpdate();
}

SegmentedSwitch::~SegmentedSwitch() = default;

juce::Button& SegmentedSwitch::segment (int index) { return *segments[static_cast<size_t> (index)]; }

int SegmentedSwitch::idealWidth() const
{
    int widest = 0;
    for (const auto& s : segments)
        widest = std::max (widest, staple::textWidth (segmentFont(), s->getName()));
    return static_cast<int> (segments.size()) * (widest + 2 * segmentPadding) + 4;
}

void SegmentedSwitch::show (float value)
{
    choice = juce::jlimit (0, static_cast<int> (segments.size()) - 1, juce::roundToInt (value));
    for (size_t i = 0; i < segments.size(); ++i)
        segments[i]->setToggleState (static_cast<int> (i) == choice, juce::dontSendNotification);
    repaint();
}

void SegmentedSwitch::resized()
{
    auto area = getLocalBounds().reduced (2);
    const int each = area.getWidth() / std::max (1, static_cast<int> (segments.size()));
    for (auto& s : segments)
        s->setBounds (area.removeFromLeft (each));
}

void SegmentedSwitch::paint (juce::Graphics& g)
{
    const auto track = getLocalBounds().toFloat();
    const float radius = track.getHeight() / 2.0f;
    g.setColour (juce::Colours::black.withAlpha (0.28f));
    g.fillRoundedRectangle (track, radius);
    g.setColour (colour::line2);
    g.drawRoundedRectangle (track.reduced (0.5f), radius, 1.0f);
    if (segments.empty())
        return;
    // The chosen segment raised: a lighter face, an amber hairline under its top.
    const auto thumb = segments[static_cast<size_t> (choice)]->getBounds().toFloat();
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xFF34363C), thumb.getX(), thumb.getY(), juce::Colour (0xFF25272C), thumb.getX(),
                                             thumb.getBottom(), false));
    g.fillRoundedRectangle (thumb, thumb.getHeight() / 2.0f);
    g.setColour (colour::curveMain.withAlpha (0.55f));
    g.drawRoundedRectangle (thumb.reduced (0.5f), thumb.getHeight() / 2.0f, 1.0f);
}

// ---- ThresholdLine --------------------------------------------------------------------------------------------

namespace
{
juce::Font pillFont() { return staple::font (size::fs2, staple::Weight::semiBold); }
constexpr float pillHeight = 20.0f, pillLeft = 14.0f;

juce::String dbText (double db)
{
    const auto magnitude = juce::String (std::abs (db), 1);
    return (db < -0.05 ? juce::String::fromUTF8 ("\xe2\x88\x92") : juce::String()) + magnitude + " dB";
}
} // namespace

ThresholdLine::ThresholdLine (PluginProcessor& p, juce::RangedAudioParameter& threshold)
    : plugkit::ui::EditorTick::Client (static_cast<juce::Component&> (*this)),
      processor (p),
      parameter (threshold),
      attachment (threshold, [this] (float) { repaint(); })
{
    setName ("Threshold Line");
    setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
    shownDb = processor.heldSettings().thresholdDb;
}

ThresholdLine::~ThresholdLine() = default;

std::optional<float> ThresholdLine::position() const
{
    if (shownDb < -plugkit::ui::LevelGraph::scaleDb)
        return std::nullopt;
    return static_cast<float> (-shownDb / plugkit::ui::LevelGraph::scaleDb);
}

float ThresholdLine::lineY() const
{
    const auto share = position().value_or (1.0f);
    return juce::jlimit (0.5f, static_cast<float> (getHeight()) - 0.5f, share * static_cast<float> (getHeight()));
}

juce::Rectangle<float> ThresholdLine::pillBounds() const
{
    const float width = static_cast<float> (staple::textWidth (pillFont(), dbText (shownDb))) + 18.0f;
    const float y = juce::jlimit (2.0f, std::max (2.0f, static_cast<float> (getHeight()) - pillHeight - 2.0f), lineY() - pillHeight / 2.0f);
    return { pillLeft, y, width, pillHeight };
}

void ThresholdLine::tick (double)
{
    const double db = processor.heldSettings().thresholdDb;
    if (! juce::exactlyEqual (db, shownDb))
    {
        shownDb = db;
        repaint();
    }
}

void ThresholdLine::paint (juce::Graphics& g)
{
    if (! position())
        return;
    const bool lit = hovered || dragging;
    const float y = lineY();
    // The line, from the pill to the right edge, brighter while it is hovered or dragged.
    const auto pill = pillBounds();
    g.setColour (colour::curveMain.withMultipliedAlpha (lit ? 0.95f : 0.7f));
    g.fillRect (juce::Rectangle<float> (pill.getRight(), y - (lit ? 1.0f : 0.5f), static_cast<float> (getWidth()) - pill.getRight(), lit ? 2.0f : 1.0f));
    // The pill: amber with dark text while held, otherwise dark with amber text and an amber edge.
    g.setColour (lit ? colour::curveMain : colour::menu.withAlpha (0.92f));
    g.fillRoundedRectangle (pill, pill.getHeight() / 2.0f);
    g.setColour (colour::curveMain.withAlpha (lit ? 1.0f : 0.6f));
    g.drawRoundedRectangle (pill.reduced (0.5f), pill.getHeight() / 2.0f, 1.0f);
    g.setColour (lit ? colour::menu : colour::curveMain);
    g.setFont (pillFont());
    g.drawText (dbText (shownDb), pill, juce::Justification::centred, false);
}

bool ThresholdLine::hitTest (int x, int y)
{
    if (! position())
        return false;
    return std::abs (static_cast<float> (y) - lineY()) <= grabDistance || pillBounds().contains (static_cast<float> (x), static_cast<float> (y));
}

void ThresholdLine::mouseEnter (const juce::MouseEvent&)
{
    hovered = true;
    repaint();
}

void ThresholdLine::mouseExit (const juce::MouseEvent&)
{
    hovered = false;
    repaint();
}

void ThresholdLine::mouseDown (const juce::MouseEvent&)
{
    dragging = true;
    dragStartDb = parameter.convertFrom0to1 (parameter.getValue());
    attachment.beginGesture();
    repaint();
}

void ThresholdLine::mouseDrag (const juce::MouseEvent& e)
{
    const float dbPerPixel = static_cast<float> (plugkit::ui::LevelGraph::scaleDb) / static_cast<float> (std::max (1, getHeight()));
    const float scale = e.mods.isShiftDown() ? 0.25f : 1.0f;
    const auto range = parameter.getNormalisableRange();
    const float db = juce::jlimit (range.start, range.end, dragStartDb - static_cast<float> (e.getDistanceFromDragStartY()) * dbPerPixel * scale);
    attachment.setValueAsPartOfGesture (db);
    shownDb = db;
    repaint();
}

void ThresholdLine::mouseUp (const juce::MouseEvent&)
{
    dragging = false;
    attachment.endGesture();
    repaint();
}

void ThresholdLine::mouseDoubleClick (const juce::MouseEvent&)
{
    attachment.setValueAsCompleteGesture (parameter.convertFrom0to1 (parameter.getDefaultValue()));
}

std::unique_ptr<juce::AccessibilityHandler> ThresholdLine::createAccessibilityHandler()
{
    return createIgnoredAccessibilityHandler (*this);
}

// ---- ControlSlab ----------------------------------------------------------------------------------------------

namespace
{
// The bell's spread, as a share of the width, and the wash's and the top hairline's strength (eq1's Band panel).
constexpr float bellSigma = 0.14f, washTop = 0.09f, washMid = 0.025f, hairlineAlpha = 0.45f;
} // namespace

ControlSlab::ControlSlab()
{
    setName ("Controls");
    setInterceptsMouseClicks (false, false);
}

void ControlSlab::setDividers (std::vector<juce::Rectangle<int>> lines)
{
    dividers = std::move (lines);
    repaint();
}

void ControlSlab::resized()
{
    const float w = static_cast<float> (getWidth()), h = static_cast<float> (getHeight());
    const float top = bell, r = size::r3, sigma = bellSigma * w;
    const auto bellAt = [&] (float x) { return top - static_cast<float> (bell) * std::exp (-(x - w / 2.0f) * (x - w / 2.0f) / (2.0f * sigma * sigma)); };
    slab.clear();
    slab.startNewSubPath (0.0f, top + r);
    slab.quadraticTo (0.0f, top, r, top);
    for (float x = r; x <= w - r; x += 2.0f)
        slab.lineTo (x, bellAt (x));
    slab.lineTo (w - r, top);
    slab.quadraticTo (w, top, w, top + r);
    slab.lineTo (w, h - r);
    slab.quadraticTo (w, h, w - r, h);
    slab.lineTo (r, h);
    slab.quadraticTo (0.0f, h, 0.0f, h - r);
    slab.closeSubPath();
}

void ControlSlab::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    const auto amber = colour::curveMain;
    g.setColour (juce::Colour (0xF0141619));
    g.fillPath (slab);
    {
        const juce::Graphics::ScopedSaveState saved (g);
        g.reduceClipRegion (slab);
        const juce::Point<float> top { bounds.getCentreX(), 0.0f };
        const float rx = 0.55f * bounds.getWidth(), ry = 1.2f * bounds.getHeight();
        staple::fillSquashedRadial (g, { top.x - rx, 0.0f, 2.0f * rx, ry }, top, rx, ry / rx, amber.withAlpha (washTop),
                                    std::pair { 0.55, amber.withAlpha (washMid) });
    }
    // The hairline along the top edge and its bell, 0 at both ends and brightest at the centre.
    {
        juce::Path edge;
        const float w = bounds.getWidth(), sigma = bellSigma * w;
        for (int i = 0; i <= static_cast<int> (w / 2.0f); ++i)
        {
            const float x = 2.0f * static_cast<float> (i);
            const float y = static_cast<float> (bell) - static_cast<float> (bell) * std::exp (-(x - w / 2.0f) * (x - w / 2.0f) / (2.0f * sigma * sigma)) + 0.5f;
            if (i == 0)
                edge.startNewSubPath (x, y);
            else
                edge.lineTo (x, y);
        }
        juce::ColourGradient line (amber.withAlpha (0.0f), 0.0f, 0.0f, amber.withAlpha (0.0f), w, 0.0f, false);
        line.addColour (0.5, amber.withAlpha (hairlineAlpha));
        g.setGradientFill (line);
        g.strokePath (edge, juce::PathStrokeType (1.0f));
    }
    g.setColour (colour::fill2);
    for (const auto& d : dividers)
        g.fillRect (d);
}

// ---- Body -----------------------------------------------------------------------------------------------------

Body::Body (PluginProcessor& p)
    : plugkit::ui::EditorTick::Client (static_cast<juce::Component&> (*this)),
      processor (p),
      history (*this, p),
      graph (history, &LevelRecord::inputDb, &LevelRecord::outputDb, &LevelRecord::gainReductionDb, p, p.globalBypassValue()),
      threshold (p, parameter (parameters::thresholdId)),
      reduction (history, &LevelRecord::gainReductionDb, "Gate Gain Reduction"),
      output (p),
      gateMode (parameter (parameters::gateModeId)),
      detectionSource (parameter (parameters::detectionSourceId))
{
    setName ("Body");
    for (juce::Component* c : { static_cast<juce::Component*> (&graph), static_cast<juce::Component*> (&threshold),
                                static_cast<juce::Component*> (&reduction), static_cast<juce::Component*> (&reductionLabel),
                                static_cast<juce::Component*> (&output), static_cast<juce::Component*> (&outputLabel),
                                static_cast<juce::Component*> (&slab), static_cast<juce::Component*> (&gateMode),
                                static_cast<juce::Component*> (&detectionSource) })
        addAndMakeVisible (*c);

    thresholdKnob = &addKnob (parameters::thresholdId, "Threshold", staple::tokens::knob::gain);
    rangeKnob = &addKnob (parameters::rangeId, "Range", staple::tokens::knob::gain);
    ratioKnob = &addKnob (parameters::ratioId, "Ratio", staple::tokens::knob::q);
    attackKnob = &addKnob (parameters::attackId, "Attack", staple::tokens::knob::q);
    holdKnob = &addKnob (parameters::holdId, "Hold", staple::tokens::knob::q);
    releaseKnob = &addKnob (parameters::releaseId, "Release", staple::tokens::knob::gain);
    highPassKnob = &addKnob (parameters::keyHighPassId, "High-Pass", staple::tokens::knob::q);
    lowPassKnob = &addKnob (parameters::keyLowPassId, "Low-Pass", staple::tokens::knob::q);
    kneeKnob = &addKnob (parameters::kneeId, "Knee", staple::tokens::knob::q);
    hysteresisKnob = &addKnob (parameters::hysteresisId, "Hysteresis", staple::tokens::knob::q);
    lookaheadKnob = &addKnob (parameters::lookaheadId, "Lookahead", staple::tokens::knob::q);

    for (auto* button : { &keyHighPass, &keyLowPass, &keyListen, &lookaheadOn, &expand })
        setUpToggle (*button);
    keyHighPassAttachment = std::make_unique<juce::ButtonParameterAttachment> (parameter (parameters::keyHighPassOnId), keyHighPass);
    keyLowPassAttachment = std::make_unique<juce::ButtonParameterAttachment> (parameter (parameters::keyLowPassOnId), keyLowPass);
    lookaheadAttachment = std::make_unique<juce::ButtonParameterAttachment> (parameter (parameters::lookaheadOnId), lookaheadOn);
    keyListen.setToggleState (processor.keyListen(), juce::dontSendNotification);
    keyListen.onClick = [this] { processor.setKeyListen (keyListen.getToggleState()); };
    keyListen.setLitColour (colour::curveMain);
    expand.setToggleState (processor.expandedView(), juce::dontSendNotification);
    expand.onClick = [this] { setExpanded (expand.getToggleState()); };

    // Tab goes as the eye does: Gate Mode, the main row left to right, then the advanced row.
    int order = 0;
    for (juce::Component* c : { static_cast<juce::Component*> (&gateMode), static_cast<juce::Component*> (&thresholdKnob->knob()),
                                static_cast<juce::Component*> (&rangeKnob->knob()), static_cast<juce::Component*> (&releaseKnob->knob()),
                                static_cast<juce::Component*> (&attackKnob->knob()), static_cast<juce::Component*> (&holdKnob->knob()),
                                static_cast<juce::Component*> (&ratioKnob->knob()), static_cast<juce::Component*> (&keyHighPass), static_cast<juce::Component*> (&highPassKnob->knob()),
                                static_cast<juce::Component*> (&keyLowPass), static_cast<juce::Component*> (&lowPassKnob->knob()),
                                static_cast<juce::Component*> (&keyListen), static_cast<juce::Component*> (&expand),
                                static_cast<juce::Component*> (&detectionSource), static_cast<juce::Component*> (&kneeKnob->knob()), static_cast<juce::Component*> (&hysteresisKnob->knob()),
                                static_cast<juce::Component*> (&lookaheadOn), static_cast<juce::Component*> (&lookaheadKnob->knob()) })
        c->setExplicitFocusOrder (++order);

    setExpanded (processor.expandedView());
    tick (0.0);
}

Body::~Body() = default;

void Body::setUpToggle (staple::IconButton& button)
{
    button.setClickingTogglesState (true);
    button.setTooltip (button.getName());
    button.setTitle (button.getName());
    addAndMakeVisible (button);
}

juce::RangedAudioParameter& Body::parameter (const juce::String& id)
{
    auto* found = processor.parameterState().getParameter (id);
    jassert (found != nullptr);
    return *found;
}

LabelledKnob& Body::addKnob (const juce::String& parameterId, const juce::String& label, float diameter)
{
    knobs.push_back (std::make_unique<LabelledKnob> (parameter (parameterId), label, diameter));
    addAndMakeVisible (*knobs.back());
    return *knobs.back();
}

staple::Knob& Body::knob (const juce::String& parameterId)
{
    const auto name = parameter (parameterId).getName (64);
    for (auto& k : knobs)
        if (k->getName() == name)
            return k->knob();
    jassertfalse;
    return knobs.front()->knob();
}

bool Body::isExpanded() const { return processor.expandedView(); }

void Body::setExpanded (bool expanded)
{
    processor.setExpandedView (expanded);
    expand.setToggleState (expanded, juce::dontSendNotification);
    // Up opens the row above, down folds it away.
    expand.setIconRotation (expanded ? juce::MathConstants<float>::pi : 0.0f);
    expand.setTooltip (expanded ? "Hide the advanced controls" : "Show the advanced controls");
    for (juce::Component* c : { static_cast<juce::Component*> (&detectionSource), static_cast<juce::Component*> (kneeKnob), static_cast<juce::Component*> (hysteresisKnob),
                                static_cast<juce::Component*> (lookaheadKnob), static_cast<juce::Component*> (&lookaheadOn) })
        c->setVisible (expanded);
    resized();
}

void Body::tick (double)
{
    const auto settings = processor.heldSettings();
    const bool gating = settings.gateMode == plugkit::dynamics::GateMode::Gate;
    for (auto* k : { ratioKnob, kneeKnob })
        if (k->knob().isEnabled() != gating)
        {
            k->knob().setEnabled (gating);
            k->repaint();
        }
    if (keyListen.getToggleState() != settings.keyListen)
        keyListen.setToggleState (settings.keyListen, juce::dontSendNotification);
    // Lookahead's knob dims while its switch is off.
    if (lookaheadKnob->knob().isEnabled() != settings.lookaheadOn)
    {
        lookaheadKnob->knob().setEnabled (settings.lookaheadOn);
        lookaheadKnob->repaint();
    }

    const bool bypassed = processor.globalBypassValue().load() > 0.5f;
    const bool reducing = reduction.shownDb() > 1.0;
    const juce::String now = bypassed ? "Bypassed" : ! reducing ? "Open" : gating ? "Closed" : "Ducking";
    if (now != state)
    {
        state = now;
        repaint (stateArea().toNearestInt().expanded (4));
    }
}

juce::Rectangle<float> Body::stateArea() const
{
    // Right of the Gate Mode switch, in the graph's top-left corner.
    return { static_cast<float> (gateMode.getRight()) + 16.0f, static_cast<float> (gateMode.getY()), 120.0f,
             static_cast<float> (SegmentedSwitch::height) };
}

void Body::paintOverChildren (juce::Graphics& g)
{
    // The Gate's state: a dot (amber while it lets the audio through, dim while it holds it down) and the word.
    const auto area = stateArea();
    const bool passing = state == "Open";
    const juce::Rectangle<float> dot { area.getX(), area.getCentreY() - 3.5f, 7.0f, 7.0f };
    g.setColour (state == "Bypassed" ? colour::text3.withMultipliedAlpha (0.5f) : passing ? colour::curveMain : colour::text3);
    g.fillEllipse (dot);
    g.setColour (passing ? colour::text2 : colour::text3);
    g.setFont (staple::labelFont().withExtraKerningFactor (size::capsTracking));
    g.drawText (state.toUpperCase(), area.withTrimmedLeft (15.0f), juce::Justification::centredLeft, false);

    // Detection Source's label, on the advanced row's label baseline as the knobs' are.
    if (detectionSource.isVisible())
    {
        g.setColour (colour::text3);
        g.drawText ("KEY SOURCE",
                    juce::Rectangle<int> (detectionSource.getX(), kneeKnob->getBottom() - LabelledKnob::labelHeight, detectionSource.getWidth(),
                                          LabelledKnob::labelHeight),
                    juce::Justification::centred, false);
    }
}

void Body::resized()
{
    auto area = getLocalBounds();
    const bool expanded = isExpanded();
    const int bigRow = thresholdKnob->idealHeight();
    const int smallRow = attackKnob->idealHeight();

    // The main row: Threshold, Range and Release large; Attack, Hold and Ratio smaller; the Key filters and Key Listen.
    const int mainWidth = 3 * heroColumn, timeWidth = 3 * column;
    const int keyWidth = 2 * (buttonSize + column) + 8 + buttonSize;
    const int slabWidth = 2 * ControlSlab::paddingSide + mainWidth + timeWidth + keyWidth + 2 * dividerSpace;
    // The advanced row, when open, above it: Detection Source, then Knee and Hysteresis, then Lookahead.
    const int advancedHeight = expanded ? smallRow + advancedGap : 0;
    const int slabHeight = ControlSlab::bell + ControlSlab::paddingTop + advancedHeight + bigRow + ControlSlab::paddingBottom;
    const auto slabBounds = area.withSizeKeepingCentre (std::min (slabWidth, area.getWidth()), slabHeight).withBottomY (area.getBottom());
    slab.setBounds (slabBounds);

    // The graph and its meters above, running down behind the bell into the graph's fading lower edge.
    auto top = area.withBottom (slabBounds.getY() + ControlSlab::bell + graphUnderBell);
    auto meters = top.removeFromRight (2 * meterWidth + gap).withTrimmedBottom (graphUnderBell + ControlSlab::bell);
    const auto placeMeter = [&meters] (juce::Component& meter, juce::Component& label) {
        auto columnArea = meters.removeFromLeft (meterWidth);
        label.setBounds (columnArea.removeFromBottom (plugkit::ui::MeterLabel::lineHeight));
        meter.setBounds (columnArea);
    };
    placeMeter (reduction, reductionLabel);
    meters.removeFromLeft (gap);
    placeMeter (output, outputLabel);
    top.removeFromRight (gap);
    graph.setBounds (top);
    // The line takes the graph's scale, so it covers exactly the graph.
    threshold.setBounds (top);
    // Gate Mode, chosen once per use, in the graph's top-left corner with the Gate's state beside it.
    gateMode.setBounds (top.getX() + 14, top.getY() + 10, gateMode.idealWidth(), SegmentedSwitch::height);

    // The chevron on the bell's crown.
    expand.setBounds (juce::Rectangle<int> (buttonSize, buttonSize).withCentre ({ slabBounds.getCentreX(), slabBounds.getY() + 14 }));

    auto content = slabBounds.withTrimmedTop (ControlSlab::bell + ControlSlab::paddingTop)
                       .withTrimmedBottom (ControlSlab::paddingBottom)
                       .reduced (ControlSlab::paddingSide, 0);
    auto advanced = content.removeFromTop (advancedHeight).withTrimmedBottom (advancedGap);
    auto row = content; // bigRow tall; every label on its bottom

    // Each small knob's face centre, so a switch beside it lines up with it.
    const auto faceCentreY = [] (juce::Rectangle<int> r) {
        return r.getBottom() - LabelledKnob::labelHeight - LabelledKnob::labelGap - static_cast<int> (staple::tokens::knob::q) / 2;
    };

    std::vector<juce::Rectangle<int>> dividers;
    const auto divide = [&] (int x, juce::Rectangle<int> r) {
        dividers.push_back (juce::Rectangle<int> (x - slabBounds.getX(), r.getY() - slabBounds.getY(), 1, r.getHeight()));
    };

    thresholdKnob->setBounds (row.removeFromLeft (heroColumn));
    rangeKnob->setBounds (row.removeFromLeft (heroColumn));
    releaseKnob->setBounds (row.removeFromLeft (heroColumn));
    divide (row.getX() + dividerSpace / 2, row);
    row.removeFromLeft (dividerSpace);
    attackKnob->setBounds (row.removeFromLeft (column));
    holdKnob->setBounds (row.removeFromLeft (column));
    ratioKnob->setBounds (row.removeFromLeft (column));
    divide (row.getX() + dividerSpace / 2, row);
    row.removeFromLeft (dividerSpace);
    const auto placeFilter = [&] (juce::Button& onOff, LabelledKnob& k) {
        onOff.setBounds (juce::Rectangle<int> (buttonSize, buttonSize).withCentre ({ row.getX() + buttonSize / 2, faceCentreY (row) }));
        row.removeFromLeft (buttonSize);
        k.setBounds (row.removeFromLeft (column));
    };
    placeFilter (keyHighPass, *highPassKnob);
    placeFilter (keyLowPass, *lowPassKnob);
    row.removeFromLeft (8);
    keyListen.setBounds (juce::Rectangle<int> (buttonSize, buttonSize).withCentre ({ row.getX() + buttonSize / 2, faceCentreY (row) }));

    if (expanded)
    {
        // Centred over the main row, with a hairline under it.
        const int advancedWidth = detectionSource.idealWidth() + dividerSpace + 2 * column + dividerSpace + buttonSize + column;
        auto r = advanced.withSizeKeepingCentre (std::min (advancedWidth, advanced.getWidth()), advanced.getHeight());
        detectionSource.setBounds (r.removeFromLeft (detectionSource.idealWidth())
                                       .withSizeKeepingCentre (detectionSource.idealWidth(), SegmentedSwitch::height)
                                       .withCentre ({ r.getX() - detectionSource.idealWidth() / 2, faceCentreY (advanced) }));
        divide (r.getX() + dividerSpace / 2, r);
        r.removeFromLeft (dividerSpace);
        kneeKnob->setBounds (r.removeFromLeft (column));
        hysteresisKnob->setBounds (r.removeFromLeft (column));
        divide (r.getX() + dividerSpace / 2, r);
        r.removeFromLeft (dividerSpace);
        lookaheadOn.setBounds (juce::Rectangle<int> (buttonSize, buttonSize).withCentre ({ r.getX() + buttonSize / 2, faceCentreY (r) }));
        r.removeFromLeft (buttonSize);
        lookaheadKnob->setBounds (r.removeFromLeft (column));
        dividers.push_back (juce::Rectangle<int> (ControlSlab::paddingSide, advanced.getBottom() + advancedGap / 2 - slabBounds.getY(),
                                                  slabBounds.getWidth() - 2 * ControlSlab::paddingSide, 1));
    }

    slab.setDividers (std::move (dividers));
}

} // namespace gate1
