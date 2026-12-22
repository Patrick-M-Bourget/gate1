#pragma once

#include "Body.h"
#include "PluginProcessor.h"
#include "plugkit/ui/EditorShell.h"
#include "plugkit/ui/FooterSelector.h"
#include "plugkit/ui/PluginFooter.h"

#include <juce_audio_processors/juce_audio_processors.h>

namespace gate1
{

// Key follows Input. Source recalls the starting settings as one undo step.
// Character, Gate Mode and Lookahead precede the standard Output and UI Scale controls.
class Footer final : public plugkit::ui::PluginFooter
{
public:
    explicit Footer (PluginProcessor& processor);

    plugkit::ui::FooterSelector& sourceSelector() { return source; }
    plugkit::ui::FooterSelector& keySelector() { return key; }

private:
    plugkit::ui::FooterSelector source, mode, key;
public:
    plugkit::ui::FooterSelector& modeSelector() { return mode; }
    plugkit::ui::gate::Character character;
    plugkit::ui::gate::Lookahead ahead;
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

private:
    Body bodyComponent;
    Footer footerComponent;
};

} // namespace gate1
