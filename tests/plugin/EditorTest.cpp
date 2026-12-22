#include "Parameters.h"
#include "PluginEditor.h"
#include "Sources.h"
#include "TemporaryProcessor.h"
#include "plugkit/test/EditorHarness.h"
#include "plugkit/ui/HeaderBar.h"
#include "plugkit/ui/staple/Help.h"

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

TEST_CASE ("The footer is laid out as every plugin's: Input, Key, Source, Character, Mode and Lookahead, then Output and UI Scale")
{
    namespace footer = staple::tokens::footer;
    Editor host;
    auto& editor = dynamic_cast<gate1::PluginEditor&> (*host.editor);
    auto& bar = editor.footer();
    for (juce::Component* c : { static_cast<juce::Component*> (&bar.sourceSelector()),
                                static_cast<juce::Component*> (&bar.keySelector()), static_cast<juce::Component*> (&bar.outputReadout()),
                                static_cast<juce::Component*> (&bar.uiScaleMenu()) })
    {
        CAPTURE (c->getName());
        CHECK (c->isShowing());
        CHECK (bar.getLocalBounds().contains (c->getBounds()));
        CHECK (c->getHeight() == footer::itemHeight);
    }
    CHECK (bar.inputReadout().getX() == footer::inset);
    CHECK (bar.keySelector().getX() == bar.inputReadout().getRight() + footer::gap);
    // On the right: the Output readout, then UI Scale at the far right.
    CHECK (bar.outputReadout().getRight() + footer::gap == bar.uiScaleMenu().getX());
    CHECK (bar.uiScaleMenu().getRight() == bar.getWidth() - footer::inset);
    CHECK (bar.character.readout.getX() == bar.sourceSelector().getRight() + footer::gap);
    CHECK (bar.modeSelector().getX() == bar.character.readout.getRight() + footer::gap);
    CHECK (bar.sourceSelector().getX() == bar.keySelector().getRight() + footer::gap);
    CHECK (bar.modeSelector().getRight() <= bar.ahead.power.getX());
    CHECK (bar.ahead.power.getRight() <= bar.ahead.time.getX());
    CAPTURE (bar.sourceSelector().getWidth(), bar.modeSelector().getWidth(), bar.keySelector().getWidth(),
             bar.character.readout.getWidth(), bar.ahead.time.getWidth());
    CHECK (bar.ahead.time.getRight() < bar.outputReadout().getX());
    CHECK (bar.keySelector().getRight() < bar.outputReadout().getX());
    // Tab: Key, Source, Output.
    CHECK (bar.keySelector().getExplicitFocusOrder() < bar.sourceSelector().getExplicitFocusOrder());
    CHECK (bar.keySelector().getExplicitFocusOrder() < bar.outputReadout().getExplicitFocusOrder());
}

TEST_CASE ("The footer's Key selector picks where the gate listens, one undo step, and follows the host")
{
    namespace ids = gate1::parameters;
    Editor host;
    auto& editor = dynamic_cast<gate1::PluginEditor&> (*host.editor);
    auto& selector = editor.footer().keySelector();
    auto& chip = selector.chip();
    CHECK (chip.isShowing());
    CHECK (selector.getLabel() == "Key");
    CHECK (chip.getButtonText() == "Internal");
    CHECK (staple::helpAt (&selector, &editor).text.contains ("Gate stays open"));
    const int steps = host.processor.session().editHistory().undoSteps();
    chip.pick (1);
    host.settleUntil ([&] { return chip.getButtonText() == "External"; });
    CHECK (host.value (ids::detectionSourceId) > 0.5f);
    CHECK (chip.getButtonText() == "External");
    CHECK (host.processor.session().editHistory().undoSteps() == steps + 1);
    host.processor.session().editHistory().undo();
    host.settleUntil ([&] { return chip.getButtonText() == "Internal"; });
    CHECK (host.value (ids::detectionSourceId) < 0.5f);
    // It follows the host.
    host.set (ids::detectionSourceId, 1.0f);
    host.settleUntil ([&] { return chip.getButtonText() == "External"; });
    CHECK (chip.getButtonText() == "External");
    const int ideal = selector.getIdealWidth();
    auto* bus = host.processor.getBus (true, 1);
    REQUIRE (bus != nullptr);
    REQUIRE (bus->enable (false));
    REQUIRE (host.settleUntil ([&] { return chip.getButtonText() == "No bus"; }));
    CHECK (selector.getIdealWidth() == ideal);
    const auto menu = chip.menu();
    REQUIRE (menu.getNumItems() == 2);
    juce::PopupMenu::MenuItemIterator items (menu);
    REQUIRE (items.next());
    REQUIRE (items.next());
    CHECK (items.getItem().text == "External (no sidechain bus)");
    CHECK (host.value (ids::detectionSourceId) > 0.5f);
    REQUIRE (bus->enable (true));
    CHECK (host.settleUntil ([&] { return chip.getButtonText() == "External"; }));
}

TEST_CASE ("The header's power button switches Global Bypass, without moving the footer")
{
    Editor host;
    auto& editor = dynamic_cast<gate1::PluginEditor&> (*host.editor);
    auto& bar = editor.footer();
    CHECK (editor.header().globalBypass().button().getTitle() == "Global Bypass");
    CHECK_FALSE (editor.header().globalBypass().isBypassed());
    const int sourceX = bar.sourceSelector().getX();
    auto& power = editor.header().globalBypass().button();
    const auto at = power.getLocalBounds().toFloat().getCentre();
    power.mouseDown (harness::mouseEvent (power, at, juce::ModifierKeys::leftButtonModifier, at));
    power.mouseUp (harness::mouseEvent (power, at, {}, at));
    host.settleUntil ([&] { return host.value (gate1::parameters::globalBypassId) > 0.5f && editor.header().globalBypass().isBypassed(); });
    CHECK (host.value (gate1::parameters::globalBypassId) > 0.5f);
    CHECK (editor.header().globalBypass().isBypassed());
    CHECK (bar.sourceSelector().getX() == sourceX);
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

TEST_CASE ("The footer's Source selector picks the Gate Source and writes its settings, as one undo step")
{
    using Catch::Matchers::WithinAbs;
    namespace ids = gate1::parameters;
    Editor host;
    auto& editor = dynamic_cast<gate1::PluginEditor&> (*host.editor);
    auto& selector = editor.footer().sourceSelector();
    auto& chip = selector.chip();
    CHECK (chip.isShowing());
    // eq1's look: "Source" as its label, the Source in its box.
    CHECK (selector.getLabel() == "Source");
    CHECK (chip.getButtonText() == "Drums");
    host.set (ids::thresholdId, -33.0f);
    const int steps = host.processor.session().editHistory().undoSteps();

    host.processor.chooseSource (gate1::Source::vocals);
    host.settleUntil ([&] { return chip.getButtonText() == "Vocals"; });
    CHECK (chip.getButtonText() == "Vocals");
    const auto vocals = gate1::settingsOf (gate1::Source::vocals);
    const auto middle = gate1::timingAt (gate1::Source::vocals, gate1::defaultCharacter);
    CHECK_THAT (host.value (ids::ratioId), WithinAbs (vocals.ratio, 1e-3));
    CHECK_THAT (host.value (ids::kneeId), WithinAbs (vocals.kneeDb, 1e-3));
    CHECK_THAT (host.value (ids::characterId), WithinAbs (gate1::defaultCharacter, 1e-6));
    CHECK_THAT (host.processor.heldSettings().attackMs, WithinAbs (middle.attackMs, 1e-9));
    CHECK_THAT (host.processor.heldSettings().releaseMs, WithinAbs (middle.releaseMs, 1e-9));
    CHECK (host.value (ids::keyHighPassOnId) > 0.5f);
    // Gate Threshold and Gate Range are the track's, not the source's: they stay.
    CHECK_THAT (host.value (ids::thresholdId), WithinAbs (-33.0, 1e-3));
    CHECK (host.processor.session().editHistory().undoSteps() == steps + 1);
}

TEST_CASE ("Picking a Gate Source puts Character in the middle of its path and takes the timing trims off")
{
    using Catch::Matchers::WithinAbs;
    namespace ids = gate1::parameters;
    Editor host;
    host.set (ids::characterId, 0.1f);
    host.set (ids::holdTrimId, 0.5f);
    host.set (ids::keyFilterSlopeId, 2.0f);
    host.processor.chooseSource (gate1::Source::bass);
    host.settle();
    CHECK_THAT (host.value (ids::characterId), WithinAbs (gate1::defaultCharacter, 1e-6));
    CHECK_THAT (host.value (ids::holdTrimId), WithinAbs (0.0, 1e-6));
    CHECK_THAT (host.processor.heldSettings().holdMs, WithinAbs (gate1::timingAt (gate1::Source::bass, gate1::defaultCharacter).holdMs, 1e-9));
    // Each Source's key filters are tuned at 12 dB/oct, so a pick sets Key Filter Slope back there.
    CHECK_THAT (host.processor.heldSettings().keyFilterSlope, WithinAbs (12.0, 1e-9));
}

TEST_CASE ("Each Gate Source's Character path runs from tight to natural through its knots, every time only ever growing")
{
    for (int i = 0; i < gate1::sourceCount; ++i)
    {
        const auto source = static_cast<gate1::Source> (i);
        CAPTURE (gate1::sourceNames()[i]);
        const auto& s = gate1::settingsOf (source);
        REQUIRE (s.knotCount >= 2);
        CHECK (juce::exactlyEqual (s.knots[0].character, 0.0));
        CHECK (juce::exactlyEqual (s.knots[static_cast<size_t> (s.knotCount - 1)].character, 1.0));
        // Each knot is on the path exactly.
        for (int k = 0; k < s.knotCount; ++k)
        {
            const auto& knot = s.knots[static_cast<size_t> (k)];
            const auto at = gate1::timingAt (source, knot.character);
            CHECK (std::abs (at.attackMs - knot.timing.attackMs) < 1.0e-9);
            CHECK (std::abs (at.holdMs - knot.timing.holdMs) < 1.0e-9);
            CHECK (std::abs (at.releaseMs - knot.timing.releaseMs) < 1.0e-9);
        }
        // Turning toward Natural never makes any time shorter, and the ends differ.
        gate1::Timing last = gate1::timingAt (source, 0.0);
        for (int step = 1; step <= 100; ++step)
        {
            const auto now = gate1::timingAt (source, step / 100.0);
            CHECK (now.attackMs >= last.attackMs - 1.0e-12);
            CHECK (now.holdMs >= last.holdMs - 1.0e-12);
            CHECK (now.releaseMs >= last.releaseMs - 1.0e-12);
            last = now;
        }
        const auto tight = gate1::timingAt (source, 0.0), natural = gate1::timingAt (source, 1.0);
        CHECK (tight.attackMs < natural.attackMs);
        CHECK (tight.holdMs < natural.holdMs);
        CHECK (tight.releaseMs < natural.releaseMs);
    }
}

TEST_CASE ("A trim multiplies its time by up to four either way, inside the time's range")
{
    const gate1::Timing base { 1.0, 50.0, 200.0 };
    const auto none = gate1::trimmed (base, {});
    CHECK (std::abs (none.holdMs - 50.0) < 1.0e-12);
    const auto up = gate1::trimmed (base, { 1.0, 0.5, -1.0 });
    CHECK (std::abs (up.attackMs - 4.0) < 1.0e-12);
    CHECK (std::abs (up.holdMs - 100.0) < 1.0e-12);
    CHECK (std::abs (up.releaseMs - 50.0) < 1.0e-12);
    // Past the trim's ends: kept at them. Past a time's range: kept inside it.
    CHECK (std::abs (gate1::trimmed (base, { 3.0, 0.0, 0.0 }).attackMs - 4.0) < 1.0e-12);
    CHECK (std::abs (gate1::trimmed ({ 0.02, 1.0, 10.0 }, { -1.0, 0.0, -1.0 }).attackMs - gate1::parameterRanges::attack.low) < 1.0e-12);
    CHECK (std::abs (gate1::trimmed ({ 0.02, 1.0, 10.0 }, { -1.0, 0.0, -1.0 }).releaseMs - gate1::parameterRanges::release.low) < 1.0e-12);
    // And back: the trim that moves one time to another.
    CHECK (std::abs (gate1::trimFor (100.0, 200.0) - 0.5) < 1.0e-12);
    CHECK (juce::exactlyEqual (gate1::trimFor (100.0, 10000.0), gate1::trimHigh));
    CHECK (juce::exactlyEqual (gate1::trimFor (100.0, 1.0), gate1::trimLow));
}

TEST_CASE ("Every control says what it does in the help strip, hidden panels' too")
{
    Editor host;
    INFO (staple::describeControlsWithoutHelp (*host.editor, true));
    CHECK (staple::controlsWithoutHelp (*host.editor, true).empty());
}
