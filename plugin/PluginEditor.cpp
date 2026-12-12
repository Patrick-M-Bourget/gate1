#include "PluginEditor.h"

#include "Parameters.h"

#include <algorithm>

namespace gate1
{

namespace
{
staple::ChoiceChip::Config sourceChipConfig (PluginProcessor& processor)
{
    const auto names = sourceNames();
    staple::ChoiceChip::Config config;
    config.text = [names] (int choice) { return "Source: " + names[choice]; };
    config.choose = [&processor] (int choice) { processor.chooseSource (static_cast<Source> (choice)); };
    // Each step would write a Source's settings, so up and down don't step it.
    config.steps = false;
    return config;
}
} // namespace

Footer::Footer (PluginProcessor& p)
    : plugkit::ui::EditorTick::Client (static_cast<juce::Component&> (*this)),
      processor (p),
      source (*p.parameterState().getParameter (parameters::sourceId), p.session().editHistory(), sourceChipConfig (p)),
      uiScale (p.session())
{
    setName ("Footer");
    output.makeDraggable();
    outputGainAttachment = std::make_unique<juce::SliderParameterAttachment> (
        *p.parameterState().getParameter (parameters::outputGainId), output.outputGain());
    output.outputGain().onValueChange = [this] { tick (0.0); };
    int order = 0;
    for (juce::Component* child : { static_cast<juce::Component*> (&source), static_cast<juce::Component*> (&output), static_cast<juce::Component*> (&uiScale) })
    {
        addAndMakeVisible (*child);
        child->setExplicitFocusOrder (++order);
    }
    tick (0.0);
}

void Footer::tick (double)
{
    const auto settings = processor.heldSettings();
    const auto text = plugkit::ui::outputReadoutText (settings.outputGainDb);
    if (output.getButtonText() != text)
    {
        output.setButtonText (text);
        resized();
    }
    output.setNotApplied (settings.globalBypass);
}

void Footer::resized()
{
    auto row = getLocalBounds().reduced (inset, 0);
    row = row.withSizeKeepingCentre (row.getWidth(), buttonSize);
    uiScale.setBounds (row.removeFromRight (buttonSize));
    row.removeFromRight (gap);
    output.setBounds (row.removeFromRight (std::max (outputWidth, output.getIdealWidth())));
    row.removeFromLeft (gap);
    source.setBounds (row.removeFromLeft (source.widestIdealWidth()));
}

PluginEditor::PluginEditor (PluginProcessor& p)
    : EditorShell (p, p.session(), { "gate1", parameters::globalBypassId }), bodyComponent (p), footerComponent (p)
{
    content().addAndMakeVisible (bodyComponent);
    bodyComponent.setExplicitFocusOrder (firstFocusOrder);
    footerComponent.uiScaleMenu().onPicked = [this] (int) { applyUiScale(); };
    open (footerComponent);
}

void PluginEditor::layOutBody (juce::Rectangle<int> area)
{
    bodyComponent.setBounds (area);
}

} // namespace gate1
