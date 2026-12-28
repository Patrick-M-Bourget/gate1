// The editor at its default size with and without key filtering, drum-like hits playing so the graph and meters
// are alive: renders for checking the layout by eye. Hidden: run with GATE1_SCREENS set to a folder and the [.screens]
// tag (plugkit's scripts/check.sh screens <folder>).

#include "PluginEditor.h"
#include "TemporaryProcessor.h"
#include "plugkit/test/EditorHarness.h"
#include "plugkit/ui/HelpStrip.h"
#include "plugkit/ui/staple/Help.h"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <numbers>

using Editor = harness::OpenEditor<host::TemporaryProcessor>;

namespace
{

// As BodyTest's playHits: a 1 kHz hit every 0.4 s dying away over a quiet noise floor, each 20 ms block letting the
// editor's timers run.
void playHits (Editor& host, double seconds)
{
    host.processor.prepareToPlay (48000.0, 960);
    juce::AudioBuffer<float> buffer (host.processor.getTotalNumInputChannels(), 960);
    juce::MidiBuffer midi;
    juce::Random noise (1);
    for (int block = 0, n = 0; block < static_cast<int> (seconds * 50); ++block)
    {
        buffer.clear();
        for (int i = 0; i < 960; ++i, ++n)
        {
            const double sinceHit = std::fmod (n / 48000.0, 0.4);
            const double tone = 0.5 * std::exp (-sinceHit / 0.06) * std::sin (2.0 * std::numbers::pi * 1000.0 * n / 48000.0);
            const double floor = 0.0005 * (noise.nextDouble() * 2.0 - 1.0);
            for (int ch = 0; ch < 2; ++ch)
                buffer.setSample (ch, i, static_cast<float> (tone + floor));
        }
        host.processor.processBlock (buffer, midi);
        host.settle (20);
    }
}

} // namespace

TEST_CASE ("Snapshots: the editor with and without key filtering, with hits playing", "[.screens]")
{
    Editor host;
    auto& editor = dynamic_cast<gate1::PluginEditor&> (*host.editor);
    host.settle();
    playHits (host, 3.0);
    host.settleAnimations();
    harness::writeSnapshot (*host.editor, "gate", {}, 2.0f);

    host.set (gate1::parameters::styleId, 2.0f);
    host.set (gate1::parameters::attackId, 1.0f);
    host.settleAnimations();
    harness::writeSnapshot (*host.editor, "drums", {}, 2.0f);

    host.set (gate1::parameters::keyHighPassOnId, 1.0f);
    host.settle();
    playHits (host, 1.2);
    host.settleAnimations();
    harness::writeSnapshot (*host.editor, "key-filter", {}, 2.0f);

    // Hysteresis at 8 dB: the dashed close line under the Threshold line, at rest and hovered.
    host.set (gate1::parameters::hysteresisId, 8.0f);
    host.settle();
    playHits (host, 1.2);
    host.settleAnimations();
    harness::writeSnapshot (*host.editor, "hysteresis-close-line", {}, 2.0f);
    auto& close = editor.body().closeLine();
    const auto at = *close.handleCentre();
    close.mouseEnter (harness::mouseEvent (close, at, {}, at));
    host.settle();
    harness::writeSnapshot (*host.editor, "hysteresis-close-line-hovered", {}, 2.0f);
}

TEST_CASE ("Snapshots: the help strip under the pointer on the controls that gained a line", "[.screens]")
{
    Editor host;
    host.settleAnimations();
    auto* strip = harness::findChild<plugkit::ui::HelpStrip> (*host.editor);
    REQUIRE (strip != nullptr);
    for (const auto* title : { "Output Meter", "Gate Threshold", "Depth", "Hysteresis", "Lookahead" })
    {
        // The control whose own line has that title, as the pointer over it shows.
        auto* control = harness::findChild<juce::Component> (*host.editor, [title] (juce::Component& c) {
            return staple::helpTextOf (c).isNotEmpty() && staple::helpAt (&c).title == title;
        });
        REQUIRE (control != nullptr);
        strip->showHelpOf (control);
        if (juce::String (title) == "Output Meter")
            CHECK (strip->shown().text.endsWith ("dBFS"));
        host.settle();
        harness::writeSnapshot (*host.editor, juce::String ("help-") + juce::String (title).toLowerCase().replace (" ", "-"), {}, 2.0f);
    }
}
