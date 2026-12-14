#pragma once

#include "Body.h"
#include "PluginProcessor.h"
#include "plugkit/ui/EditorShell.h"
#include "plugkit/ui/EditorTick.h"
#include "plugkit/ui/FooterAdvanced.h"
#include "plugkit/ui/FooterBypass.h"
#include "plugkit/ui/FooterSelector.h"
#include "plugkit/ui/OutputPopover.h"
#include "plugkit/ui/OutputReadout.h"
#include "plugkit/ui/UiScaleMenu.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>

namespace gate1
{

// The footer along the editor's bottom, as every plugin's (plugkit's Footer component): at its far left Global Bypass
// (plugkit-ui's FooterBypass), then the Gate Source selector, "Source" with "Drums" in its box (FooterSelector), opening
// a menu of the Sources, a pick writing that sound's starting settings (PluginProcessor::chooseSource) as one undo
// step, then the Key selector, "Key" with "Internal" or "External": where the gate listens, this track or the DAW's
// sidechain (a routing choice, so a footer dropdown as plugkit's main panel row rule has it); on its right Advanced (FooterAdvanced), which opens and closes the body's advanced row, then the Output
// readout, draggable as Output Gain, which opens eq1's output popover (plugkit-ui's OutputPopover: Output Gain, Pan
// Mode, Output Pan, Phase Invert and Auto Gain), and the UI Scale menu. It reads the processor on the editor's tick.
class Footer final : public juce::Component, private plugkit::ui::EditorTick::Client
{
public:
    explicit Footer (PluginProcessor& processor);

    void resized() override;

    plugkit::ui::OutputReadout& outputReadout() { return output; }
    plugkit::ui::OutputPopover& outputPopover() { return popover; }
    plugkit::ui::UiScaleMenu& uiScaleMenu() { return uiScale; }
    plugkit::ui::FooterBypass& globalBypass() { return bypass; }
    plugkit::ui::FooterSelector& sourceSelector() { return source; }
    plugkit::ui::FooterSelector& keySelector() { return key; }
    plugkit::ui::FooterAdvanced& advanced() { return advancedToggle; }

private:
    void tick (double seconds) override;

    PluginProcessor& processor;
    plugkit::ui::FooterBypass bypass;
    plugkit::ui::FooterSelector source, key;
    plugkit::ui::FooterAdvanced advancedToggle;
    plugkit::ui::OutputReadout output;
    std::unique_ptr<juce::SliderParameterAttachment> outputGainAttachment;
    plugkit::ui::OutputPopover popover;
    plugkit::ui::UiScaleMenu uiScale;
};

// gate1's editor: plugkit's Editor Shell (the header, the Preset browser, A/B Compare, undo and redo, the UI Scale
// and the editor-wide keys) with the plugin's own body (Body.h): its graph, meters and controls, and its footer.
class PluginEditor final : public plugkit::ui::EditorShell
{
public:
    explicit PluginEditor (PluginProcessor& processor);

    // The body's area: what the plugin's own controls fill.
    Body& body() { return bodyComponent; }
    Footer& footer() { return footerComponent; }

protected:
    void layOutBody (juce::Rectangle<int> area) override;

private:
    Body bodyComponent;
    Footer footerComponent;
};

} // namespace gate1
