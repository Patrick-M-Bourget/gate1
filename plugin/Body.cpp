#include "Body.h"

#include "Parameters.h"
#include "plugkit/ui/staple/Fonts.h"
#include "plugkit/ui/staple/Tokens.h"

#include <algorithm>

namespace gate1
{

namespace colour = staple::tokens::colour;

LabelledKnob::LabelledKnob (juce::RangedAudioParameter& parameter, const juce::String& text)
    : dial (staple::tokens::knob::q, parameter.getName (64)), attachment (parameter, dial), label (text)
{
    setName (parameter.getName (64));
    dial.setTitle (parameter.getName (64));
    dial.setTooltip (parameter.getName (64));
    dial.setArcColour (colour::curveMain);
    addAndMakeVisible (dial);
}

void LabelledKnob::resized()
{
    auto area = getLocalBounds();
    const int side = dial.getIdealSize();
    dial.setBounds (area.removeFromTop (side).withSizeKeepingCentre (side, side));
}

void LabelledKnob::paint (juce::Graphics& g)
{
    g.setColour (colour::text3);
    g.setFont (staple::labelFont().withExtraKerningFactor (staple::tokens::size::capsTracking));
    g.drawText (label.toUpperCase(), getLocalBounds().removeFromBottom (labelHeight), juce::Justification::centred, false);
}

ThresholdLine::ThresholdLine (PluginProcessor& p) : plugkit::ui::EditorTick::Client (static_cast<juce::Component&> (*this)), processor (p)
{
    setName ("Threshold Line");
    setInterceptsMouseClicks (false, false);
    shownDb = processor.heldSettings().thresholdDb;
}

std::optional<float> ThresholdLine::position() const
{
    if (shownDb < -plugkit::ui::LevelGraph::scaleDb)
        return std::nullopt;
    return static_cast<float> (-shownDb / plugkit::ui::LevelGraph::scaleDb);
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
    if (const auto share = position())
    {
        const float y = juce::jlimit (0.5f, static_cast<float> (getHeight()) - 0.5f, *share * static_cast<float> (getHeight()));
        g.setColour (colour::curveMain.withMultipliedAlpha (0.7f));
        g.drawHorizontalLine (juce::roundToInt (y), 0.0f, static_cast<float> (getWidth()));
    }
}

std::unique_ptr<juce::AccessibilityHandler> ThresholdLine::createAccessibilityHandler()
{
    return createIgnoredAccessibilityHandler (*this);
}

namespace
{
// The Gate Lookahead switch's chip: "Lookahead On" or "Lookahead Off", its menu "On" and "Off".
staple::ChoiceChip::Config lookaheadChipConfig()
{
    staple::ChoiceChip::Config config;
    config.text = [] (int choice) { return juce::String (choice == 1 ? "Lookahead On" : "Lookahead Off"); };
    config.item = [] (int choice) { return juce::String (choice == 1 ? "On" : "Off"); };
    return config;
}
} // namespace

Body::Body (PluginProcessor& p)
    : plugkit::ui::EditorTick::Client (static_cast<juce::Component&> (*this)),
      processor (p),
      history (*this, p),
      graph (history, &LevelRecord::inputDb, &LevelRecord::outputDb, &LevelRecord::gainReductionDb, p, p.globalBypassValue()),
      threshold (p),
      reduction (history, &LevelRecord::gainReductionDb, "Gate Gain Reduction"),
      output (p),
      gateMode (parameter (parameters::gateModeId), p.session().editHistory(), {}),
      detectionSource (parameter (parameters::detectionSourceId), p.session().editHistory(), {}),
      lookaheadOn (parameter (parameters::lookaheadOnId), p.session().editHistory(), lookaheadChipConfig())
{
    setName ("Body");
    for (juce::Component* c : { static_cast<juce::Component*> (&graph), static_cast<juce::Component*> (&threshold),
                                static_cast<juce::Component*> (&reduction), static_cast<juce::Component*> (&reductionLabel),
                                static_cast<juce::Component*> (&output), static_cast<juce::Component*> (&outputLabel) })
        addAndMakeVisible (*c);

    gateKnobs = { &addKnob (parameters::thresholdId, "Threshold"), &addKnob (parameters::rangeId, "Range"),
                  &addKnob (parameters::ratioId, "Ratio"),         &addKnob (parameters::attackId, "Attack"),
                  &addKnob (parameters::holdId, "Hold"),           &addKnob (parameters::releaseId, "Release") };
    keyKnobs = { &addKnob (parameters::keyHighPassId, "High-Pass"), &addKnob (parameters::keyLowPassId, "Low-Pass") };
    expandedKnobs = { &addKnob (parameters::kneeId, "Knee"), &addKnob (parameters::hysteresisId, "Hysteresis"),
                      &addKnob (parameters::lookaheadId, "Lookahead") };

    for (auto* chip : { &gateMode, &detectionSource, &lookaheadOn })
    {
        chip->setChevron (true);
        addAndMakeVisible (*chip);
    }
    for (auto* button : { &keyHighPass, &keyLowPass, &keyListen, &expand })
    {
        button->setClickingTogglesState (true);
        button->setTooltip (button->getName());
        button->setTitle (button->getName());
        addAndMakeVisible (*button);
    }
    keyHighPassAttachment = std::make_unique<juce::ButtonParameterAttachment> (parameter (parameters::keyHighPassOnId), keyHighPass);
    keyLowPassAttachment = std::make_unique<juce::ButtonParameterAttachment> (parameter (parameters::keyLowPassOnId), keyLowPass);
    keyListen.setToggleState (processor.keyListen(), juce::dontSendNotification);
    keyListen.onClick = [this] { processor.setKeyListen (keyListen.getToggleState()); };
    expand.setToggleState (processor.expandedView(), juce::dontSendNotification);
    expand.onClick = [this] { setExpanded (expand.getToggleState()); };

    // Tab goes through the controls left to right, the Gate's, then the Key's, then the expanded row's.
    int order = 0;
    gateMode.setExplicitFocusOrder (++order);
    for (auto* k : gateKnobs)
        k->knob().setExplicitFocusOrder (++order);
    detectionSource.setExplicitFocusOrder (++order);
    keyHighPass.setExplicitFocusOrder (++order);
    keyKnobs[0]->knob().setExplicitFocusOrder (++order);
    keyLowPass.setExplicitFocusOrder (++order);
    keyKnobs[1]->knob().setExplicitFocusOrder (++order);
    keyListen.setExplicitFocusOrder (++order);
    expand.setExplicitFocusOrder (++order);
    for (auto* k : { expandedKnobs[0], expandedKnobs[1] })
        k->knob().setExplicitFocusOrder (++order);
    lookaheadOn.setExplicitFocusOrder (++order);
    expandedKnobs[2]->knob().setExplicitFocusOrder (++order);

    setExpanded (processor.expandedView());
    tick (0.0);
}

Body::~Body() = default;

juce::RangedAudioParameter& Body::parameter (const juce::String& id)
{
    auto* found = processor.parameterState().getParameter (id);
    jassert (found != nullptr);
    return *found;
}

LabelledKnob& Body::addKnob (const juce::String& parameterId, const juce::String& label)
{
    knobs.push_back (std::make_unique<LabelledKnob> (parameter (parameterId), label));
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
    for (auto* k : expandedKnobs)
        k->setVisible (expanded);
    lookaheadOn.setVisible (expanded);
    resized();
}

void Body::tick (double)
{
    const auto settings = processor.heldSettings();
    const bool gating = settings.gateMode == plugkit::dynamics::GateMode::Gate;
    for (const auto* id : { parameters::ratioId, parameters::kneeId })
        if (auto& k = knob (id); k.isEnabled() != gating)
            k.setEnabled (gating);
    if (keyListen.getToggleState() != settings.keyListen)
        keyListen.setToggleState (settings.keyListen, juce::dontSendNotification);
}

void Body::paint (juce::Graphics& g)
{
    // The two groups' names over their controls.
    g.setColour (colour::text3);
    g.setFont (staple::labelFont().withExtraKerningFactor (staple::tokens::size::capsTracking));
    const auto nameOver = [&g] (const juce::Component& first, const juce::String& text) {
        g.drawText (text, first.getX(), first.getY() - groupLabelHeight - 4, 200, groupLabelHeight, juce::Justification::centredLeft, false);
    };
    nameOver (gateMode, "GATE");
    nameOver (detectionSource, "KEY");
}

void Body::resized()
{
    auto area = getLocalBounds();
    const int knobHeight = gateKnobs.front()->idealHeight();
    const int rowHeight = groupLabelHeight + 4 + chipHeight + 8 + knobHeight;
    const bool expanded = isExpanded();

    // The controls along the bottom, the expanded row (when shown) under the main one.
    auto controls = area.removeFromBottom (rowHeight + (expanded ? gap + chipHeight + 8 + knobHeight : 0));
    area.removeFromBottom (gap);

    // The meters at the right of the graph, each over its label.
    auto meters = area.removeFromRight (2 * meterWidth + gap);
    const auto placeMeter = [&meters] (juce::Component& meter, juce::Component& label) {
        auto column = meters.removeFromLeft (meterWidth);
        label.setBounds (column.removeFromBottom (plugkit::ui::MeterLabel::lineHeight));
        meter.setBounds (column);
    };
    placeMeter (reduction, reductionLabel);
    meters.removeFromLeft (gap);
    placeMeter (output, outputLabel);
    area.removeFromRight (gap);
    graph.setBounds (area);
    threshold.setBounds (area);

    // The main row: the Gate's group, then the Key's.
    auto row = controls.removeFromTop (rowHeight);
    row.removeFromTop (groupLabelHeight + 4);
    auto chips = row.removeFromTop (chipHeight);
    row.removeFromTop (8);
    const int knobWidth = gateKnobs.front()->idealWidth();

    auto gateArea = row.removeFromLeft (static_cast<int> (gateKnobs.size()) * knobWidth);
    gateMode.setBounds (chips.removeFromLeft (gateArea.getWidth()).withWidth (gateMode.widestIdealWidth()));
    for (auto* k : gateKnobs)
        k->setBounds (gateArea.removeFromLeft (knobWidth));

    row.removeFromLeft (2 * gap);
    chips.removeFromLeft (2 * gap);
    auto keyArea = row.removeFromLeft (2 * (buttonSize + knobWidth) + gap + buttonSize);
    detectionSource.setBounds (chips.removeFromLeft (keyArea.getWidth()).withWidth (detectionSource.widestIdealWidth()));
    const auto placeFilter = [&keyArea, knobWidth] (juce::Button& onOff, LabelledKnob& k) {
        auto button = keyArea.removeFromLeft (buttonSize);
        k.setBounds (keyArea.removeFromLeft (knobWidth));
        // Level with the knob's face, beside it.
        const int side = k.knob().getIdealSize();
        onOff.setBounds (button.withHeight (buttonSize).withY (k.getY() + (side - buttonSize) / 2));
    };
    placeFilter (keyHighPass, *keyKnobs[0]);
    placeFilter (keyLowPass, *keyKnobs[1]);
    keyArea.removeFromLeft (gap);
    const int faceTop = row.getY() + (gateKnobs.front()->knob().getIdealSize() - buttonSize) / 2;
    keyListen.setBounds (keyArea.removeFromLeft (buttonSize).withHeight (buttonSize).withY (faceTop));
    expand.setBounds (row.removeFromRight (buttonSize).withHeight (buttonSize).withY (faceTop));

    if (expanded)
    {
        controls.removeFromTop (gap);
        auto chipsBelow = controls.removeFromTop (chipHeight);
        controls.removeFromTop (8);
        for (auto* k : { expandedKnobs[0], expandedKnobs[1] })
        {
            k->setBounds (controls.removeFromLeft (knobWidth));
            chipsBelow.removeFromLeft (knobWidth);
        }
        controls.removeFromLeft (2 * gap);
        chipsBelow.removeFromLeft (2 * gap);
        lookaheadOn.setBounds (chipsBelow.removeFromLeft (lookaheadOn.widestIdealWidth()));
        expandedKnobs[2]->setBounds (controls.removeFromLeft (knobWidth));
    }
}

} // namespace gate1
