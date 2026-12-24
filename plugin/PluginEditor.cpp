#include "PluginEditor.h"

#include "Parameters.h"
#include "plugkit/ui/staple/Help.h"

namespace gate1
{

namespace
{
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
      key (*p.parameterState().getParameter (parameters::detectionSourceId), p.session().editHistory(), "Key", plugkit::ui::FooterSelector::sidechainKey (p))
{
    staple::setHelp (key, "Listen to this track or a sidechain. No bus? Enable the sidechain in your DAW or Gate stays open.", "Key");
    addLeft (key);
    plugkit::ui::gate::mountSettings (*this, ahead, mode);
}

PluginEditor::PluginEditor (PluginProcessor& p)
    : EditorShell (p, p.session(), { "gate1", parameters::globalBypassId }), bodyComponent (p), footerComponent (p)
{
    open (bodyComponent, footerComponent);
}

} // namespace gate1
