#include "PluginEditor.h"

#include "Parameters.h"
#include "plugkit/ui/staple/Help.h"

namespace gate1
{

namespace
{
juce::String styleItem (int index)
{
    static const juce::StringArray items { "Classic (original response)", "Clean (smooth opening)", "Drums (fast transients)",
                                            "Vocal (bridge short pauses)", "Guitar (preserve pick attack)", "Bass (steady low notes)" };
    return items[index];
}

plugkit::ui::OutputPopover::Options outputPopoverOptions()
{
    plugkit::ui::OutputPopover::Options options;
    options.autoGainTooltip = "Auto Gain: brings the output back to the input's loudness, so you hear the gating without a level change";
    return options;
}

plugkit::ui::PluginFooter::Config footerConfig (PluginProcessor& p)
{
    return plugkit::ui::PluginFooter::Config::standardOutput (p.parameterState(), parameters::globalBypassId, outputPopoverOptions(),
                                                               [&p] { return p.autoGainDb(); });
}
} // namespace

Footer::Footer (PluginProcessor& p)
    : PluginFooter (p, p.parameterState(), p.session(), footerConfig (p)),
      ahead (*p.parameterState().getParameter (parameters::lookaheadOnId), *p.parameterState().getParameter (parameters::lookaheadId)),
      mode (*p.parameterState().getParameter (parameters::gateModeId), p.session().editHistory(), "Mode"),
      key (*p.parameterState().getParameter (parameters::detectionSourceId), p.session().editHistory(), "Key", plugkit::ui::FooterSelector::sidechainKey (p)),
      style (*p.parameterState().getParameter (parameters::styleId), p.session().editHistory(), "Style",
             { .available = [&p] { return p.heldSettings().gateMode == plugkit::dynamics::GateMode::Gate; }, .item = styleItem })
{
    staple::setHelp (key, "Listen to this track or a sidechain. No bus? Enable the sidechain in your DAW or Gate stays open.", "Key");
    addLeft (key);
    staple::setHelp (style, "Choose the opening curve and peak memory without moving the controls. Duck keeps its own timing.", "Style");
    addRight (style);
    plugkit::ui::gate::mountSettings (*this, ahead, mode);
}

PluginEditor::PluginEditor (PluginProcessor& p)
    : EditorShell (p, p.session(), { "gate1", parameters::globalBypassId }), panel(p), bodyComponent (p), footerComponent (p)
{
    open (bodyComponent, footerComponent);
    addAndMakeVisible(marksButton);marksButton.setBounds(8,45,130,28);
    addChildComponent(panel);panel.setBounds(10,75,620,240);
    staple::setHelp (marksButton, "Mark the quietest wanted event and separate background to preview an opening threshold.", "Mark opening");
    marksButton.onClick=[this]{panel.setVisible(true);panel.toFront(false);};
}

} // namespace gate1
