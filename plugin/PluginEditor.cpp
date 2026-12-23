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
    return plugkit::ui::FooterSelector::presetChoice (config);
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
      source (*p.parameterState().getParameter (parameters::sourceId), p.session().editHistory(), plugkit::ui::gate::setupLabel, sourceChipConfig (p)),
      mode (*p.parameterState().getParameter (parameters::gateModeId), p.session().editHistory(), ""),
      key (*p.parameterState().getParameter (parameters::detectionSourceId), p.session().editHistory(), "Key", plugkit::ui::FooterSelector::sidechainKey (p)),
      character (*p.parameterState().getParameter (parameters::characterId)),
      ahead (*p.parameterState().getParameter (parameters::lookaheadOnId), *p.parameterState().getParameter (parameters::lookaheadId))
{
    staple::setHelp (key, "Listen to this track or a sidechain. No bus? Enable the sidechain in your DAW or Gate stays open.", "Key");
    addLeft (key);
    plugkit::ui::gate::mountSettings (*this, ahead, source, character, mode);
}

PluginEditor::PluginEditor (PluginProcessor& p)
    : EditorShell (p, p.session(), { "gate1", parameters::globalBypassId }), bodyComponent (p), footerComponent (p)
{
    open (bodyComponent, footerComponent);
}

} // namespace gate1
