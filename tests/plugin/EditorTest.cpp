#include "Parameters.h"
#include "PluginEditor.h"
#include "Sources.h"
#include "TemporaryProcessor.h"
#include "plugkit/test/EditorHarness.h"
#include "plugkit/ui/HeaderBar.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

using Editor = harness::OpenEditor<host::TemporaryProcessor>;

TEST_CASE ("The editor opens with the product's header, on stereo and on mono")
{
    Editor host;
    const auto channels = GENERATE (juce::AudioChannelSet::stereo(), juce::AudioChannelSet::mono());
    CAPTURE (channels.getDescription());
    host.editor.reset();
    juce::AudioProcessor::BusesLayout layout;
    layout.inputBuses.add (channels);
    layout.inputBuses.add (juce::AudioChannelSet::stereo()); // the Sidechain
    layout.outputBuses.add (channels);
    REQUIRE (host.processor.setBusesLayout (layout));
    host.processor.prepareToPlay (48000.0, 512);
    host.editor.reset (host.processor.createEditor());
    host.editor->addToDesktop (0);
    host.editor->setVisible (true);

    REQUIRE (dynamic_cast<gate1::PluginEditor*> (host.editor.get()) != nullptr);
    auto* header = harness::findChild<plugkit::ui::HeaderBar> (*host.editor);
    REQUIRE (header != nullptr);
    CHECK (header->wordmark() == "gate1");
    for (const auto* title : { "Presets", "A/B Compare", "Undo", "Redo" })
    {
        CAPTURE (title);
        host.showing<juce::Component> (title);
    }
}

TEST_CASE ("The Output readout reads Output Gain, and greys out under Global Bypass")
{
    Editor host;
    auto& editor = dynamic_cast<gate1::PluginEditor&> (*host.editor);
    auto& output = editor.footer().outputReadout();
    CHECK (output.getButtonText() == plugkit::ui::outputReadoutText (0.0));

    host.set (gate1::parameters::outputGainId, -6.0f);
    host.settleUntil ([&] { return output.getButtonText() == plugkit::ui::outputReadoutText (-6.0); });
    CHECK (output.getButtonText() == plugkit::ui::outputReadoutText (-6.0));
    CHECK_FALSE (output.isNotApplied());

    host.set (gate1::parameters::globalBypassId, 1.0f);
    host.settleUntil ([&] { return output.isNotApplied(); });
    CHECK (output.isNotApplied());
}

TEST_CASE ("Cmd-B toggles Global Bypass, as one undo step")
{
    Editor host;
    auto& editor = dynamic_cast<gate1::PluginEditor&> (*host.editor);
    const int steps = host.processor.session().editHistory().undoSteps();
    CHECK (editor.keyPressed (juce::KeyPress ('b', juce::ModifierKeys::commandModifier, 0)));
    CHECK (host.value (gate1::parameters::globalBypassId) > 0.5f);
    CHECK (host.processor.session().editHistory().undoSteps() == steps + 1);
    CHECK (editor.keyPressed (juce::KeyPress ('b', juce::ModifierKeys::commandModifier, 0)));
    CHECK (host.value (gate1::parameters::globalBypassId) < 0.5f);
}

TEST_CASE ("The footer's Source chip picks the Gate Source and writes its settings, as one undo step")
{
    using Catch::Matchers::WithinAbs;
    namespace ids = gate1::parameters;
    Editor host;
    auto& editor = dynamic_cast<gate1::PluginEditor&> (*host.editor);
    auto& chip = editor.footer().sourceChip();
    CHECK (chip.isShowing());
    CHECK (chip.getButtonText() == "Source: Drums");
    host.set (ids::thresholdId, -33.0f);
    const int steps = host.processor.session().editHistory().undoSteps();

    host.processor.chooseSource (gate1::Source::vocals);
    host.settleUntil ([&] { return chip.getButtonText() == "Source: Vocals"; });
    CHECK (chip.getButtonText() == "Source: Vocals");
    const auto vocals = gate1::settingsOf (gate1::Source::vocals);
    const auto middle = gate1::timingAt (gate1::Source::vocals, gate1::defaultCharacter);
    CHECK_THAT (host.value (ids::ratioId), WithinAbs (vocals.ratio, 1e-3));
    CHECK_THAT (host.value (ids::kneeId), WithinAbs (vocals.kneeDb, 1e-3));
    CHECK_THAT (host.value (ids::attackId), WithinAbs (middle.attackMs, middle.attackMs * 0.01));
    CHECK_THAT (host.value (ids::releaseId), WithinAbs (middle.releaseMs, middle.releaseMs * 0.01));
    CHECK (host.value (ids::keyHighPassOnId) > 0.5f);
    // Gate Threshold and Gate Range are the track's, not the source's: they stay.
    CHECK_THAT (host.value (ids::thresholdId), WithinAbs (-33.0, 1e-3));
    CHECK (host.processor.session().editHistory().undoSteps() == steps + 1);
    CHECK (host.processor.heldCharacter().has_value());
}

TEST_CASE ("Each Gate Source's Character runs from tight to natural, and reads back from its timing")
{
    for (int i = 0; i < gate1::sourceCount; ++i)
    {
        const auto source = static_cast<gate1::Source> (i);
        CAPTURE (gate1::sourceNames()[i]);
        const auto tight = gate1::timingAt (source, 0.0), natural = gate1::timingAt (source, 1.0);
        CHECK (tight.attackMs < natural.attackMs);
        CHECK (tight.holdMs < natural.holdMs);
        CHECK (tight.releaseMs < natural.releaseMs);
        for (const double c : { 0.0, 0.25, 0.5, 0.9, 1.0 })
        {
            const auto back = gate1::characterOf (source, gate1::timingAt (source, c));
            REQUIRE (back.has_value());
            CHECK (std::abs (*back - c) < 1.0e-6);
        }
        // Off the range: Custom.
        auto off = gate1::timingAt (source, 0.5);
        off.holdMs *= 4.0;
        CHECK_FALSE (gate1::characterOf (source, off).has_value());
    }
    // Drums' middle is the plugin's defaults, so a fresh gate1 reads Balanced.
    const auto drums = gate1::timingAt (gate1::Source::drums, gate1::defaultCharacter);
    CHECK (std::abs (drums.attackMs - 1.0) < 1.0e-9);
    CHECK (std::abs (drums.holdMs - 20.0) < 1.0e-9);
    CHECK (std::abs (drums.releaseMs - 100.0) < 1.0e-9);
}
