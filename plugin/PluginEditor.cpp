#include "PluginEditor.h"

#include "Parameters.h"
#include "plugkit/ui/staple/Tokens.h"

#include <algorithm>

namespace gate1
{

namespace
{
staple::ChoiceChip::Config sourceChipConfig (PluginProcessor& processor)
{
    const auto names = sourceNames();
    staple::ChoiceChip::Config config;
    config.text = [names] (int choice) { return names[choice]; };
    config.choose = [&processor] (int choice) { processor.chooseSource (static_cast<Source> (choice)); };
    // Each step would write a Source's settings, so up and down don't step it.
    config.steps = false;
    return config;
}
} // namespace

Footer::Footer (PluginProcessor& p)
    : plugkit::ui::EditorTick::Client (static_cast<juce::Component&> (*this)),
      processor (p),
      bypass (p.parameterState(), parameters::globalBypassId),
      source (*p.parameterState().getParameter (parameters::sourceId), p.session().editHistory(), "Source", sourceChipConfig (p)),
      uiScale (p.session())
{
    setName ("Footer");
    bypass.onChange = [this] (bool) {
        tick (0.0);
        resized();
    };
    advancedToggle.setOpen (p.expandedView());
    output.makeDraggable();
    outputGainAttachment = std::make_unique<juce::SliderParameterAttachment> (
        *p.parameterState().getParameter (parameters::outputGainId), output.outputGain());
    output.outputGain().onValueChange = [this] { tick (0.0); };
    int order = 0;
    for (juce::Component* child : { static_cast<juce::Component*> (&bypass), static_cast<juce::Component*> (&source),
                                    static_cast<juce::Component*> (&advancedToggle), static_cast<juce::Component*> (&output),
                                    static_cast<juce::Component*> (&uiScale) })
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
    // A restored session can open or close the advanced row.
    if (advancedToggle.isOpen() != processor.expandedView())
        advancedToggle.setOpen (processor.expandedView());
}

void Footer::resized()
{
    namespace footer = staple::tokens::footer;
    auto row = getLocalBounds().reduced (footer::inset, 0);
    row = row.withSizeKeepingCentre (row.getWidth(), footer::itemHeight);
    // Global Bypass, then the Source selector, which moves over while "Bypassed" shows.
    bypass.setBounds (row.removeFromLeft (bypass.getIdealWidth()));
    row.removeFromLeft (footer::gap);
    source.setBounds (row.removeFromLeft (source.getIdealWidth()));
    // From the right: UI Scale, the Output readout, then Advanced, first of the right-hand side.
    uiScale.setBounds (row.removeFromRight (footer::itemHeight));
    row.removeFromRight (footer::gap);
    output.setBounds (row.removeFromRight (std::max (footer::outputWidth, output.getIdealWidth())));
    row.removeFromRight (footer::gap);
    advancedToggle.setBounds (row.removeFromRight (advancedToggle.getIdealWidth()));
}

PluginEditor::PluginEditor (PluginProcessor& p)
    : EditorShell (p, p.session(), { "gate1", parameters::globalBypassId }), bodyComponent (p), footerComponent (p)
{
    content().addAndMakeVisible (bodyComponent);
    bodyComponent.setExplicitFocusOrder (firstFocusOrder);
    // The footer's Advanced opens and closes the body's advanced row, and shows it as it is.
    footerComponent.advanced().onToggle = [this] (bool open) { bodyComponent.setExpanded (open); };
    bodyComponent.onExpandedChange = [this] (bool open) { footerComponent.advanced().setOpen (open); };
    footerComponent.uiScaleMenu().onPicked = [this] (int) { applyUiScale(); };
    open (footerComponent);
}

void PluginEditor::layOutBody (juce::Rectangle<int> area)
{
    bodyComponent.setBounds (area);
}

} // namespace gate1
