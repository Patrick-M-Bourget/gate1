#include "PluginEditor.h"

#include "Parameters.h"
#include "plugkit/ui/staple/Help.h"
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

// eq1's output popover, with no Output Meter toggle (gate1's meters always show), and Auto Gain's tooltip for a gate.
plugkit::ui::OutputPopover::Options outputPopoverOptions()
{
    plugkit::ui::OutputPopover::Options options;
    options.autoGainTooltip = "Auto Gain: brings the output back to the input's loudness, so you hear the gating without a level change";
    return options;
}
} // namespace

Footer::Footer (PluginProcessor& p)
    : plugkit::ui::EditorTick::Client (static_cast<juce::Component&> (*this)),
      processor (p),
      bypass (p.parameterState(), parameters::globalBypassId),
      source (*p.parameterState().getParameter (parameters::sourceId), p.session().editHistory(), "Source", sourceChipConfig (p)),
      key (*p.parameterState().getParameter (parameters::detectionSourceId), p.session().editHistory(), "Key"),
      popover (p, p.parameterState(), outputPopoverOptions()),
      uiScale (p.session())
{
    setName ("Footer");
    bypass.onChange = [this] (bool) {
        tick (0.0);
        resized();
    };
    output.makeDraggable();
    outputGainAttachment = std::make_unique<juce::SliderParameterAttachment> (
        *p.parameterState().getParameter (parameters::outputGainId), output.outputGain());
    output.outputGain().onValueChange = [this] { tick (0.0); };
    popover.attachTo (output, *this);
    staple::setHelp (source, "What you're gating: Drums, Vocals, Guitar or Bass. Sets the timing Character moves through.", "Source");
    staple::setHelp (key, "Listen to this track, or to a sidechain from your DAW.", "Key");
    int order = 0;
    for (juce::Component* child : { static_cast<juce::Component*> (&bypass), static_cast<juce::Component*> (&source),
                                    static_cast<juce::Component*> (&key), static_cast<juce::Component*> (&advancedToggle), static_cast<juce::Component*> (&output),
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
    // Output Gain, plus Auto Gain's correction while it is on, as eq1's readout shows its estimate.
    const auto text = plugkit::ui::outputReadoutText (settings.output.gainDb + (settings.autoGain ? processor.autoGainDb() : 0.0),
                                                      plugkit::ui::outputGainSilentDb);
    if (output.getButtonText() != text)
    {
        output.setButtonText (text);
        resized();
    }
    output.setNotApplied (settings.globalBypass);
}

void Footer::resized()
{
    namespace footer = staple::tokens::footer;
    auto row = getLocalBounds().reduced (footer::inset, 0);
    row = row.withSizeKeepingCentre (row.getWidth(), footer::itemHeight);
    // Global Bypass, then the Source and Key selectors, which move over while "Bypassed" shows.
    bypass.setBounds (row.removeFromLeft (bypass.getIdealWidth()));
    row.removeFromLeft (footer::gap);
    source.setBounds (row.removeFromLeft (source.getIdealWidth()));
    row.removeFromLeft (footer::gap);
    key.setBounds (row.removeFromLeft (key.getIdealWidth()));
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
    // The footer's Advanced opens and closes the body's advanced row, and shows it open or closed as the body does,
    // a restored session included.
    footerComponent.advanced().onToggle = [this] (bool open) { bodyComponent.setExpanded (open); };
    bodyComponent.onExpandedChange = [this] (bool open) { footerComponent.advanced().setOpen (open); };
    footerComponent.advanced().setOpen (bodyComponent.isExpanded());
    footerComponent.uiScaleMenu().onPicked = [this] (int) { applyUiScale(); };
    open (footerComponent);
}

void PluginEditor::layOutBody (juce::Rectangle<int> area)
{
    bodyComponent.setBounds (area);
}

} // namespace gate1
