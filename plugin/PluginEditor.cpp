#include "PluginEditor.h"

#include "Parameters.h"
#include "plugkit/ui/staple/Help.h"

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

plugkit::ui::PluginFooter::Config footerConfig (PluginProcessor& p)
{
    plugkit::ui::PluginFooter::Config config;
    config.globalBypassId = parameters::globalBypassId;
    config.outputGainId = parameters::outputGainId;
    // Output Gain, plus Auto Gain's correction while it is on, as eq1's readout shows its estimate.
    config.read = [&p] {
        const auto settings = p.heldSettings();
        return plugkit::ui::PluginFooter::Reading { settings.output.gainDb + (settings.autoGain ? p.autoGainDb() : 0.0), settings.globalBypass };
    };
    config.popover = outputPopoverOptions();
    return config;
}
} // namespace

Footer::Footer (PluginProcessor& p)
    : PluginFooter (p, p.parameterState(), p.session(), footerConfig (p)),
      source (*p.parameterState().getParameter (parameters::sourceId), p.session().editHistory(), "Source", sourceChipConfig (p)),
      key (*p.parameterState().getParameter (parameters::detectionSourceId), p.session().editHistory(), "Key")
{
    staple::setHelp (source, "What you're gating: Drums, Vocals, Guitar or Bass. Sets the timing Character moves through.", "Source");
    staple::setHelp (key, "Listen to this track, or to a sidechain from your DAW.", "Key");
    addLeft (source);
    addLeft (key);
    addRight (advancedToggle);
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
