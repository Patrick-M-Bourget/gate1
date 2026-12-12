#include "Body.h"

#include "Parameters.h"
#include "plugkit/ui/staple/Fonts.h"
#include "plugkit/ui/staple/Painting.h"
#include "plugkit/ui/staple/Tokens.h"
#include "plugkit/ui/staple/controls/HandlePainting.h"

#include <algorithm>
#include <cmath>

namespace gate1
{

namespace colour = staple::tokens::colour;
namespace size = staple::tokens::size;
namespace ids = parameters;

// ---- Readouts -------------------------------------------------------------------------------------------------

namespace
{
const juce::String minus = juce::String::fromUTF8 ("\xe2\x88\x92");

juce::String number (double value)
{
    const double magnitude = std::abs (value);
    const int decimals = magnitude < 1.0 ? 2 : magnitude < 10.0 ? 1 : 0;
    return juce::String (value, decimals);
}

juce::String signedDb (double db)
{
    return (db < -0.05 ? minus : juce::String()) + number (std::abs (db)) + " dB";
}

juce::Font capsFont() { return staple::labelFont().withExtraKerningFactor (size::capsTracking); }
} // namespace

juce::String readoutText (const juce::String& id, double plain)
{
    if (id == ids::ratioId)
        return std::isinf (plain) ? juce::String ("Full") : juce::String (plain, 1) + ":1";
    if (id == ids::keyHighPassId || id == ids::keyLowPassId)
        return plain >= 1000.0 ? number (plain / 1000.0) + " kHz" : juce::String (juce::roundToInt (plain)) + " Hz";
    if (id == ids::lookaheadId)
        return timeText (plain);
    if (id == ids::rangeId)
        return signedDb (-plain);
    return (id == ids::thresholdId ? signedDb (plain) : number (plain) + " dB");
}

juce::String timeText (double ms) { return number (ms) + " ms"; }

juce::String characterText (double c)
{
    return c < 0.2 ? "Tight" : c < 0.4 ? "Fairly tight" : c < 0.6 ? "Balanced" : c < 0.8 ? "Fairly natural" : "Natural";
}

// ---- LabelledKnob ----------------------------------------------------------------------------------------------

LabelledKnob::LabelledKnob (juce::RangedAudioParameter& p, const juce::String& labelText, float diameter)
    : parameter (p), dial (diameter, p.getName (64)), attachment (p, dial), label (labelText)
{
    setName (p.getName (64));
    dial.setTitle (p.getName (64));
    dial.setTooltip (p.getName (64));
    dial.setArcColour (colour::curveMain);
    dial.onValueChange = [this] { repaint(); };
    addAndMakeVisible (dial);
}

juce::String LabelledKnob::valueText() const
{
    if (off != nullptr && off())
        return "Off";
    if (text != nullptr)
        return text();
    return readoutText (parameter.getParameterID(), parameter.convertFrom0to1 (parameter.getValue()));
}

void LabelledKnob::resized()
{
    auto area = getLocalBounds();
    area.removeFromTop (labelHeight + gap);
    const int side = dial.getIdealSize();
    dial.setBounds (area.removeFromTop (side).withSizeKeepingCentre (side, side));
}

void LabelledKnob::paint (juce::Graphics& g)
{
    const bool live = isEnabled() && dial.isEnabled();
    g.setFont (capsFont());
    g.setColour (live ? colour::text2 : colour::text3.withMultipliedAlpha (0.6f));
    g.drawText (label.toUpperCase(), getLocalBounds().removeFromTop (labelHeight), juce::Justification::centred, false);
    g.setFont (staple::font (size::fs3, staple::Weight::semiBold));
    g.setColour (live ? colour::curveMain : colour::text3.withMultipliedAlpha (0.6f));
    g.drawText (valueText(), getLocalBounds().removeFromBottom (valueHeight), juce::Justification::centred, false);
}

// ---- HeroControl -----------------------------------------------------------------------------------------------

HeroControl::HeroControl (const juce::String& t, const juce::String& h, float knobDiameter)
    : dial (knobDiameter, t), title (t), hint (h), diameter (knobDiameter)
{
    setName (t);
    dial.setTitle (t);
    dial.setArcColour (colour::curveMain);
    addAndMakeVisible (dial);
}

void HeroControl::setValueText (const juce::String& text)
{
    if (text != value)
    {
        value = text;
        repaint();
    }
}

void HeroControl::setHint (const juce::String& text)
{
    if (text != hint)
    {
        hint = text;
        repaint();
    }
}

void HeroControl::setEnds (const juce::String& low, const juce::String& high)
{
    lowEnd = low;
    highEnd = high;
    repaint();
}

void HeroControl::resized()
{
    auto area = getLocalBounds();
    area.removeFromTop (titleHeight + gap);
    const int side = dial.getIdealSize();
    dial.setBounds (area.removeFromTop (side).withSizeKeepingCentre (side, side));
}

void HeroControl::paint (juce::Graphics& g)
{
    auto area = getLocalBounds();
    g.setFont (staple::sectionTitleFont());
    g.setColour (colour::text1);
    g.drawText (title.toUpperCase(), area.removeFromTop (titleHeight), juce::Justification::centred, false);
    area.removeFromTop (gap + dial.getIdealSize() + gap);
    g.setFont (staple::font (size::fs5, staple::Weight::semiBold));
    g.setColour (colour::curveMain);
    g.drawText (value, area.removeFromTop (valueHeight), juce::Justification::centred, false);
    g.setFont (staple::font (size::fs2));
    g.setColour (colour::text3);
    g.drawText (hint, area.removeFromTop (hintHeight), juce::Justification::centred, true);
    if (lowEnd.isNotEmpty())
    {
        // The ends' words under the knob's two ends, where its arc starts and stops.
        const auto face = dial.getBounds().toFloat();
        const float cx = face.getCentreX();
        const float y = face.getY() + (face.getHeight() + diameter) / 2.0f - 6.0f;
        g.setFont (staple::font (size::fs1, staple::Weight::medium));
        g.setColour (colour::text3);
        g.drawText (lowEnd, juce::Rectangle<float> (0.0f, y, cx - 12.0f, 14.0f), juce::Justification::centredRight, false);
        g.drawText (highEnd, juce::Rectangle<float> (cx + 12.0f, y, static_cast<float> (getWidth()) - cx - 12.0f, 14.0f),
                    juce::Justification::centredLeft, false);
    }
}

// ---- PillButton ------------------------------------------------------------------------------------------------

namespace
{
juce::Font pillButtonFont() { return staple::font (size::fs3, staple::Weight::medium); }
} // namespace

PillButton::PillButton (const juce::String& name) : juce::Button (name)
{
    setTitle (name);
    setWantsKeyboardFocus (true);
}

int PillButton::idealWidth() const { return staple::textWidth (pillButtonFont(), getButtonText()) + 40; }

void PillButton::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    const auto r = getLocalBounds().toFloat().reduced (0.5f);
    const bool on = getToggleState();
    g.setColour (on ? colour::curveMain.withAlpha (0.16f) : (highlighted || down ? colour::fill2 : colour::fill1));
    g.fillRoundedRectangle (r, r.getHeight() / 2.0f);
    g.setColour (on ? colour::curveMain.withAlpha (0.65f) : (hasKeyboardFocus (false) ? colour::focus : colour::line3));
    g.drawRoundedRectangle (r, r.getHeight() / 2.0f, 1.0f);
    g.setFont (pillButtonFont());
    g.setColour (on ? colour::curveMain : colour::text1);
    g.drawText (getButtonText(), getLocalBounds(), juce::Justification::centred, false);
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
    const juce::Rectangle<float> pill { pillLeft, y, width, pillHeight };
    if (! clearOf.isEmpty() && pill.getBottom() > clearOf.getY() && pill.getY() < clearOf.getBottom())
        return pill.withX (clearOf.getRight() + 8.0f);
    return pill;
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
    // Its handle, over the Depth handle's drop, as comp1's display draws its handles.
    staple::handles::paint (g, { static_cast<float> (getWidth()) - DepthLine::handleInset, y },
                            { DepthLine::handleRadius, dragging, hovered, 1.0f });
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
// ---- DepthLine ------------------------------------------------------------------------------------------------

namespace
{
constexpr double scaleDb = plugkit::ui::LevelGraph::scaleDb;
} // namespace

DepthLine::DepthLine (PluginProcessor& p, juce::RangedAudioParameter& range)
    : plugkit::ui::EditorTick::Client (static_cast<juce::Component&> (*this)),
      processor (p),
      parameter (range),
      attachment (range, [this] (float) { repaint(); })
{
    setName ("Depth Line");
    setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
    const auto settings = processor.heldSettings();
    thresholdDb = settings.thresholdDb;
    rangeDb = settings.rangeDb;
}

DepthLine::~DepthLine() = default;

float DepthLine::yOf (double db) const
{
    return static_cast<float> (-db / scaleDb) * static_cast<float> (getHeight());
}

float DepthLine::floorY() const
{
    const float lowest = std::max (0.5f, static_cast<float> (getHeight()) - lowestFromBottom);
    return juce::jlimit (0.5f, lowest, yOf (thresholdDb - rangeDb));
}

std::optional<juce::Point<float>> DepthLine::handleCentre() const
{
    if (thresholdDb < -scaleDb)
        return std::nullopt;
    return juce::Point<float> { static_cast<float> (getWidth()) - handleInset, floorY() };
}

juce::Rectangle<float> DepthLine::labelBounds() const
{
    const auto centre = handleCentre().value_or (juce::Point<float> {});
    const float labelWidth = 92.0f;
    const float y = juce::jlimit (0.0f, std::max (0.0f, static_cast<float> (getHeight()) - 16.0f), centre.y - 8.0f);
    return { centre.x - handleRadius - 8.0f - labelWidth, y, labelWidth, 16.0f };
}

void DepthLine::tick (double)
{
    const auto settings = processor.heldSettings();
    if (! juce::exactlyEqual (settings.thresholdDb, thresholdDb) || ! juce::exactlyEqual (settings.rangeDb, rangeDb))
    {
        thresholdDb = settings.thresholdDb;
        rangeDb = settings.rangeDb;
        repaint();
    }
}

void DepthLine::paint (juce::Graphics& g)
{
    const auto centre = handleCentre();
    if (! centre)
        return;
    const bool lit = hovered || dragging;
    const float top = juce::jlimit (0.5f, static_cast<float> (getHeight()) - 0.5f, yOf (thresholdDb));
    const float bottom = centre->y;
    const float width = static_cast<float> (getWidth());

    // The drop: how far down the gaps go, shaded faintly across the graph and more strongly by the handle.
    if (bottom > top)
    {
        g.setColour (colour::dynRange.withAlpha (lit ? 0.10f : 0.06f));
        g.fillRect (juce::Rectangle<float> (0.0f, top, width, bottom - top));
        g.setColour (colour::dynRange.withAlpha (lit ? 0.32f : 0.22f));
        g.fillRect (juce::Rectangle<float> (centre->x - 10.0f, top, 20.0f, bottom - top));
        // The bracket from the Gate Threshold line down to the floor.
        g.setColour (colour::dynRange.withAlpha (0.9f));
        g.fillRect (juce::Rectangle<float> (centre->x - 0.75f, top, 1.5f, bottom - top));
    }

    // The floor the gaps land on, dashed.
    const float dashes[] = { 5.0f, 4.0f };
    juce::Path floor;
    floor.startNewSubPath (0.0f, bottom);
    floor.lineTo (width, bottom);
    juce::Path dashed;
    juce::PathStrokeType (1.0f).createDashedStroke (dashed, floor, dashes, 2);
    g.setColour (colour::dynRange.withAlpha (lit ? 0.85f : 0.55f));
    g.fillPath (dashed);

    // Its label, left of the handle.
    g.setFont (staple::labelFont().withExtraKerningFactor (size::capsTracking));
    g.setColour (lit ? colour::text1 : colour::text3);
    g.drawText ("DEPTH " + readoutText (ids::rangeId, rangeDb), labelBounds(), juce::Justification::centredRight, false);

    staple::handles::paint (g, *centre, { handleRadius, dragging, hovered, 1.0f });
    if (dragging)
        staple::handles::paintReadout (g, *centre, handleRadius, width, "Depth", readoutText (ids::rangeId, rangeDb));
}

bool DepthLine::hitTest (int x, int y)
{
    const auto centre = handleCentre();
    if (! centre)
        return false;
    const juce::Point<float> p { static_cast<float> (x), static_cast<float> (y) };
    return p.getDistanceFrom (*centre) <= hitRadius || labelBounds().contains (p);
}

void DepthLine::mouseEnter (const juce::MouseEvent&)
{
    hovered = true;
    repaint();
}

void DepthLine::mouseExit (const juce::MouseEvent&)
{
    hovered = false;
    repaint();
}

void DepthLine::mouseDown (const juce::MouseEvent&)
{
    dragging = true;
    dragStartDb = parameter.convertFrom0to1 (parameter.getValue());
    attachment.beginGesture();
    repaint();
}

void DepthLine::mouseDrag (const juce::MouseEvent& e)
{
    // Down is deeper, on the graph's own dB scale.
    const float dbPerPixel = static_cast<float> (scaleDb) / static_cast<float> (std::max (1, getHeight()));
    const float scale = e.mods.isShiftDown() ? 0.25f : 1.0f;
    const auto range = parameter.getNormalisableRange();
    const float db = juce::jlimit (range.start, range.end, dragStartDb + static_cast<float> (e.getDistanceFromDragStartY()) * dbPerPixel * scale);
    attachment.setValueAsPartOfGesture (db);
    rangeDb = db;
    repaint();
}

void DepthLine::mouseUp (const juce::MouseEvent&)
{
    dragging = false;
    attachment.endGesture();
    repaint();
}

void DepthLine::mouseDoubleClick (const juce::MouseEvent&)
{
    attachment.setValueAsCompleteGesture (parameter.convertFrom0to1 (parameter.getDefaultValue()));
}

std::unique_ptr<juce::AccessibilityHandler> DepthLine::createAccessibilityHandler()
{
    return createIgnoredAccessibilityHandler (*this);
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
    g.setColour (colour::raised.withAlpha (0.9f));
    g.fillRoundedRectangle (bounds, 10.0f);
    g.setColour (colour::line2);
    g.drawRoundedRectangle (bounds, 10.0f, 1.0f);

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

    // Each part's name and value under it.
    for (size_t i = 0; i < 3; ++i)
    {
        const auto which = static_cast<Handle> (i);
        const juce::Rectangle<float> caption { plot.getX() + static_cast<float> (i) * third, plot.getBottom() + 6.0f, third, 13.0f };
        const bool lit = hovered == which || dragging == which;
        g.setFont (staple::labelFont().withExtraKerningFactor (size::capsTracking));
        g.setColour (lit ? colour::text1 : colour::text3);
        g.drawText (juce::String (timingNames[i]).toUpperCase(), caption, juce::Justification::centred, false);
        g.setFont (staple::font (size::fs2, staple::Weight::semiBold));
        g.setColour (colour::curveMain);
        g.drawText (timeText (shownMs[i]), caption.translated (0.0f, 13.0f), juce::Justification::centred,
                    false);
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
// The KEY and SLOPE labels' height, over their switches.
constexpr int keyLabelHeight = 16;
} // namespace

Body::Body (PluginProcessor& p)
    : plugkit::ui::EditorTick::Client (static_cast<juce::Component&> (*this)),
      processor (p),
      history (*this, p),
      graph (history, &LevelRecord::inputDb, &LevelRecord::outputDb, &LevelRecord::gainReductionDb, p, p.globalBypassValue()),
      depth (p, parameter (ids::rangeId)),
      threshold (p, parameter (ids::thresholdId)),
      timing (p),
      reduction (history, &LevelRecord::gainReductionDb, "Gate Gain Reduction"),
      output (p),
      gateMode (parameter (ids::gateModeId)),
      detectionSource (parameter (ids::detectionSourceId)),
      keyFilterSlope (parameter (ids::keyFilterSlopeId)),
      thresholdHero ("Threshold", "Opens above this level", staple::tokens::knob::gain),
      depthHero ("Depth", "How quiet the gaps get", staple::tokens::knob::gain),
      characterHero ("Character", "How fast it opens and closes", staple::tokens::knob::gain),
      thresholdAttachment (parameter (ids::thresholdId), thresholdHero.knob()),
      depthAttachment (parameter (ids::rangeId), depthHero.knob()),
      characterAttachment (parameter (ids::characterId), characterHero.knob())
{
    setName ("Body");
    // The graph first, then what is drawn over it: the Depth drop under the Gate Threshold line, and the Timing inset.
    for (juce::Component* c : { static_cast<juce::Component*> (&graph), static_cast<juce::Component*> (&depth),
                                static_cast<juce::Component*> (&threshold), static_cast<juce::Component*> (&timing),
                                static_cast<juce::Component*> (&reduction), static_cast<juce::Component*> (&reductionLabel),
                                static_cast<juce::Component*> (&output), static_cast<juce::Component*> (&outputLabel),
                                static_cast<juce::Component*> (&slab), static_cast<juce::Component*> (&gateMode),
                                static_cast<juce::Component*> (&detectionSource), static_cast<juce::Component*> (&keyFilterSlope),
                                static_cast<juce::Component*> (&thresholdHero),
                                static_cast<juce::Component*> (&depthHero), static_cast<juce::Component*> (&characterHero),
                                static_cast<juce::Component*> (&expand) })
        addAndMakeVisible (*c);

    // The main row's knobs carry their parameters' names, as the advanced row's do, so a screen reader and a test find
    // them by it.
    for (auto [hero, id] : { std::pair { &thresholdHero, ids::thresholdId }, std::pair { &depthHero, ids::rangeId } })
    {
        const auto name = parameter (id).getName (64);
        hero->knob().setName (name);
        hero->knob().setTitle (name);
        hero->knob().setTooltip (hero->hintText());
    }
    auto& character = characterHero.knob();
    character.setName ("Gate Character");
    character.setTitle ("Gate Character");
    character.setTooltip ("Tight to Natural: how fast the Gate opens and closes, for the Gate Source. Each preset is a point on it");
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
        k->knob().setTooltip (juce::String ("Nudges the ") + what + " faster or slower from where Character sets it");
    }
    highPassKnob = &addKnob (ids::keyHighPassId, "Low cut");
    lowPassKnob = &addKnob (ids::keyLowPassId, "High cut");
    ratioKnob = &addKnob (ids::ratioId, "Ratio");
    kneeKnob = &addKnob (ids::kneeId, "Knee");
    hysteresisKnob = &addKnob (ids::hysteresisId, "Hysteresis");
    lookaheadKnob = &addKnob (ids::lookaheadId, "Lookahead");
    highPassKnob->off = [this] { return ! processor.heldSettings().keyHighPassOn; };
    lowPassKnob->off = [this] { return ! processor.heldSettings().keyLowPassOn; };
    lookaheadKnob->off = [this] { return ! processor.heldSettings().lookaheadOn; };

    for (auto* button : { &keyHighPass, &keyLowPass, &keyListen, &lookaheadOn })
        setUpToggle (*button);
    keyHighPassAttachment = std::make_unique<juce::ButtonParameterAttachment> (parameter (ids::keyHighPassOnId), keyHighPass);
    keyLowPassAttachment = std::make_unique<juce::ButtonParameterAttachment> (parameter (ids::keyLowPassOnId), keyLowPass);
    lookaheadAttachment = std::make_unique<juce::ButtonParameterAttachment> (parameter (ids::lookaheadOnId), lookaheadOn);
    keyListen.setToggleState (processor.keyListen(), juce::dontSendNotification);
    keyListen.onClick = [this] { processor.setKeyListen (keyListen.getToggleState()); };
    keyListen.setLitColour (colour::curveMain);
    for (int i = 0; i < static_cast<int> (parameterRanges::keyFilterSlopes.size()); ++i)
        keyFilterSlope.segment (i).setTooltip ("Key filter slope: " + juce::String (juce::roundToInt (parameterRanges::keyFilterSlopes[static_cast<std::size_t> (i)])) + " dB/oct");

    expand.setClickingTogglesState (true);
    expand.onClick = [this] { setExpanded (expand.getToggleState()); };

    // Tab goes as the eye does: Gate Mode, the main row left to right, Show advanced, then the advanced row.
    int order = 0;
    for (juce::Component* c : { static_cast<juce::Component*> (&gateMode), static_cast<juce::Component*> (&thresholdHero.knob()),
                                static_cast<juce::Component*> (&depthHero.knob()), static_cast<juce::Component*> (&character),
                                static_cast<juce::Component*> (&expand), static_cast<juce::Component*> (&attackKnob->knob()),
                                static_cast<juce::Component*> (&holdKnob->knob()), static_cast<juce::Component*> (&releaseKnob->knob()),
                                static_cast<juce::Component*> (&keyHighPass), static_cast<juce::Component*> (&highPassKnob->knob()),
                                static_cast<juce::Component*> (&keyLowPass), static_cast<juce::Component*> (&lowPassKnob->knob()),
                                static_cast<juce::Component*> (&keyListen), static_cast<juce::Component*> (&detectionSource),
                                static_cast<juce::Component*> (&keyFilterSlope),
                                static_cast<juce::Component*> (&ratioKnob->knob()), static_cast<juce::Component*> (&kneeKnob->knob()),
                                static_cast<juce::Component*> (&hysteresisKnob->knob()), static_cast<juce::Component*> (&lookaheadOn),
                                static_cast<juce::Component*> (&lookaheadKnob->knob()) })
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

LabelledKnob& Body::addKnob (const juce::String& parameterId, const juce::String& label)
{
    knobs.push_back (std::make_unique<LabelledKnob> (parameter (parameterId), label, smallKnob));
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
    expand.setToggleState (expanded, juce::dontSendNotification);
    expand.setButtonText (expanded ? "Hide advanced" : "Show advanced");
    expand.setTooltip (expanded ? "Hide the fine-tuning controls" : "Show every control: timing, key filter and detection");
    for (juce::Component* c : { static_cast<juce::Component*> (&detectionSource), static_cast<juce::Component*> (&keyFilterSlope),
                                static_cast<juce::Component*> (&keyHighPass), static_cast<juce::Component*> (&keyLowPass),
                                static_cast<juce::Component*> (&keyListen),
                                static_cast<juce::Component*> (&lookaheadOn) })
        c->setVisible (expanded);
    for (auto& k : knobs)
        k->setVisible (expanded);
    resized();
    repaint();
}

void Body::tick (double)
{
    // A restored session can open or close the advanced row.
    if (expand.getToggleState() != processor.expandedView())
        setExpanded (processor.expandedView());
    const auto settings = processor.heldSettings();
    const bool gating = settings.gateMode == plugkit::dynamics::GateMode::Gate;

    // The main row's readings.
    thresholdHero.setValueText (readoutText (ids::thresholdId, settings.thresholdDb));
    depthHero.setValueText (readoutText (ids::rangeId, settings.rangeDb));
    characterHero.setValueText (characterText (processor.heldCharacter()));

    // Dim what does nothing now: Gate Ratio and Gate Knee in Duck, a filter or Lookahead switched off.
    const auto dim = [] (LabelledKnob* k, bool live) {
        if (k->knob().isEnabled() != live)
            k->knob().setEnabled (live);
        k->repaint();
    };
    dim (ratioKnob, gating);
    dim (kneeKnob, gating);
    dim (highPassKnob, settings.keyHighPassOn);
    dim (lowPassKnob, settings.keyLowPassOn);
    dim (lookaheadKnob, settings.lookaheadOn);
    for (auto* k : { attackKnob, holdKnob, releaseKnob, hysteresisKnob })
        k->repaint();

    if (keyListen.getToggleState() != settings.keyListen)
        keyListen.setToggleState (settings.keyListen, juce::dontSendNotification);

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
    g.setFont (capsFont());
    g.drawText (state.toUpperCase(), area.withTrimmedLeft (15.0f), juce::Justification::centredLeft, false);

    if (! isExpanded())
        return;
    // The advanced row's group captions.
    g.setFont (staple::font (size::fs1, staple::Weight::bold).withExtraKerningFactor (size::capsTracking));
    g.setColour (colour::curveMain.withAlpha (0.8f));
    for (const auto& [name, r] : groups)
        g.drawText (name.toUpperCase(), r.withHeight (captionHeight), juce::Justification::centredLeft, false);
    // Detection Source's label, just over its switch.
    g.setFont (capsFont());
    g.setColour (colour::text2);
    g.drawText ("KEY", juce::Rectangle<int> (detectionSource.getX(), detectionSource.getY() - keyLabelHeight - 2, detectionSource.getWidth(), keyLabelHeight),
                juce::Justification::centred, false);
    // Key Filter Slope's label, just over its switch.
    g.drawText ("SLOPE", juce::Rectangle<int> (keyFilterSlope.getX(), keyFilterSlope.getY() - keyLabelHeight - 2, keyFilterSlope.getWidth(), keyLabelHeight),
                juce::Justification::centred, false);
}

void Body::resized()
{
    auto area = getLocalBounds();
    const bool expanded = isExpanded();
    const int heroRow = thresholdHero.idealHeight();
    const int smallRow = attackKnob->idealHeight();

    // The main row: Threshold, Depth and Character, and Show advanced beside them.
    const int mainWidth = 3 * HeroControl::width + 2 * groupGap + sideColumn;
    // The advanced row: Timing; Key filter (Low cut, High cut, Listen, Key source, Slope); Detection.
    const int timingWidth = 3 * column;
    const int keyWidth = 2 * (buttonSize + column) + buttonSize + gap + detectionSource.idealWidth() + gap + std::max (detectionSource.idealWidth(), keyFilterSlope.idealWidth()) - detectionSource.idealWidth();
    const int detectionWidth = 3 * column + buttonSize + column;
    const int advancedWidth = timingWidth + keyWidth + detectionWidth + 2 * groupGap;
    const int contentWidth = expanded ? std::max (mainWidth, advancedWidth) : mainWidth;
    const int slabWidth = 2 * ControlSlab::paddingSide + contentWidth;
    const int advancedHeight = expanded ? captionHeight + smallRow + advancedGap : 0;
    const int slabHeight = ControlSlab::bell + ControlSlab::paddingTop + advancedHeight + heroRow + ControlSlab::paddingBottom;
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
    // The Gate Threshold line and the Depth drop take the graph's scale, so they cover exactly the graph.
    threshold.setBounds (top);
    depth.setBounds (top);
    // Gate Mode, chosen once per use, in the graph's top-left corner with the Gate's state beside it, and the Timing
    // inset under it.
    gateMode.setBounds (top.getX() + 14, top.getY() + 10, gateMode.idealWidth(), SegmentedSwitch::height);
    timing.setBounds (top.getX() + 14, gateMode.getBottom() + 10, TimingInset::width, TimingInset::height);
    threshold.keepPillClearOf (threshold.getLocalArea (this, timing.getBounds()).toFloat());

    auto content = slabBounds.withTrimmedTop (ControlSlab::bell + ControlSlab::paddingTop)
                       .withTrimmedBottom (ControlSlab::paddingBottom)
                       .reduced (ControlSlab::paddingSide, 0);
    std::vector<juce::Rectangle<int>> dividers;
    const auto toSlab = [&slabBounds] (juce::Rectangle<int> r) { return r - slabBounds.getPosition(); };
    groups.clear();

    if (expanded)
    {
        auto advanced = content.removeFromTop (advancedHeight).withTrimmedBottom (advancedGap);
        advanced = advanced.withSizeKeepingCentre (advancedWidth, advanced.getHeight());
        const auto captionArea = advanced.removeFromTop (captionHeight);
        auto row = advanced;
        // A switch beside a knob lines up with the knob's face.
        const auto faceY = [&row] { return row.getY() + LabelledKnob::labelHeight + LabelledKnob::gap + static_cast<int> (smallKnob) / 2; };
        const auto place = [&row] (LabelledKnob* k) { k->setBounds (row.removeFromLeft (column).withHeight (k->idealHeight())); };
        const auto placeButton = [&] (juce::Component& b) {
            b.setBounds (juce::Rectangle<int> (buttonSize, buttonSize).withCentre ({ row.getX() + buttonSize / 2, faceY() }));
            row.removeFromLeft (buttonSize);
        };
        const auto group = [&] (const juce::String& name, int width) {
            groups.emplace_back (name, juce::Rectangle<int> (row.getX(), captionArea.getY(), width, captionHeight));
        };
        const auto divide = [&] {
            const int x = row.getX() + groupGap / 2;
            dividers.push_back (toSlab ({ x, captionArea.getY(), 1, captionHeight + row.getHeight() }));
            row.removeFromLeft (groupGap);
        };

        group ("Timing", timingWidth);
        for (auto* k : { attackKnob, holdKnob, releaseKnob })
            place (k);
        divide();
        group ("Key filter", keyWidth);
        placeButton (keyHighPass);
        place (highPassKnob);
        placeButton (keyLowPass);
        place (lowPassKnob);
        placeButton (keyListen);
        row.removeFromLeft (gap);
        // One column: the key's source under its label, and Key Filter Slope under its own, the two filling the
        // knobs' height.
        {
            const int width = std::max (detectionSource.idealWidth(), keyFilterSlope.idealWidth());
            const auto columnArea = row.removeFromLeft (width).withHeight (smallRow);
            const auto centred = [&columnArea] (int w, int y) {
                return juce::Rectangle<int> (w, SegmentedSwitch::height).withPosition (columnArea.getCentreX() - w / 2, columnArea.getY() + y);
            };
            detectionSource.setBounds (centred (detectionSource.idealWidth(), keyLabelHeight + 2));
            keyFilterSlope.setBounds (centred (keyFilterSlope.idealWidth(), smallRow - SegmentedSwitch::height));
        }
        divide();
        group ("Detection", detectionWidth);
        for (auto* k : { ratioKnob, kneeKnob, hysteresisKnob })
            place (k);
        placeButton (lookaheadOn);
        place (lookaheadKnob);

        // A hairline between the advanced row and the main row.
        dividers.push_back (toSlab ({ content.getX(), content.getY() - advancedGap / 2, content.getWidth(), 1 }));
    }

    auto row = content.withSizeKeepingCentre (mainWidth, content.getHeight());
    thresholdHero.setBounds (row.removeFromLeft (HeroControl::width).withHeight (heroRow));
    row.removeFromLeft (groupGap);
    depthHero.setBounds (row.removeFromLeft (HeroControl::width).withHeight (heroRow));
    row.removeFromLeft (groupGap);
    characterHero.setBounds (row.removeFromLeft (HeroControl::width).withHeight (heroRow));
    const int faceCentre = row.getY() + HeroControl::titleHeight + HeroControl::gap + thresholdHero.knob().getIdealSize() / 2;
    dividers.push_back (toSlab ({ row.getX() + groupGap / 2, row.getY() + 8, 1, heroRow - 16 }));
    row.removeFromLeft (groupGap);
    expand.setBounds (juce::Rectangle<int> (std::min (row.getWidth(), expand.idealWidth()), PillButton::height)
                          .withCentre ({ row.getCentreX(), faceCentre }));

    slab.setDividers (std::move (dividers));
}

} // namespace gate1
