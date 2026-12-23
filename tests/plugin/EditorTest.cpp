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

TEST_CASE ("Key follows Input and the Gate settings lead into Output in visual and keyboard order")
{
    namespace footer = staple::tokens::footer;
    Editor host;
    auto& bar = dynamic_cast<gate1::PluginEditor&> (*host.editor).footer();
    host.settle();
    juce::Component* previous = nullptr;
    for (auto* item : std::initializer_list<juce::Component*> {
             &bar.inputReadout(), &bar.keySelector(), &bar.ahead.power, &bar.ahead.time, &bar.sourceSelector(),
             &bar.character.readout, &bar.modeSelector(), &bar.outputReadout(), &bar.uiScaleMenu() })
    {
        CAPTURE (item->getName(), item->getX(), item->getWidth());
        CHECK (item->isShowing());
        CHECK (bar.getLocalBounds().contains (item->getBounds()));
        CHECK (item->getHeight() == footer::itemHeight);
        if (previous != nullptr)
        {
            const auto gap = item->getX() - previous->getRight();
            CHECK (gap >= 4);
            if (item != &bar.ahead.power)
                CHECK (gap <= footer::gap);
            CHECK (item->getExplicitFocusOrder() > previous->getExplicitFocusOrder());
        }
        previous = item;
    }
    CHECK (bar.inputReadout().getX() == footer::inset);
    CHECK (bar.keySelector().getX() == bar.inputReadout().getRight() + footer::gap);
    CHECK (bar.uiScaleMenu().getRight() == bar.getWidth() - footer::inset);
    for (auto* selector : { &bar.keySelector(), &bar.sourceSelector(), &bar.modeSelector() })
        CHECK (selector->getWidth() == selector->getIdealWidth());
    CHECK (bar.modeSelector().getLabel().isEmpty());
    CHECK (bar.modeSelector().chip().getTitle() == "Gate Mode");
    CHECK (bar.modeSelector().chip().getButtonText() == "Gate");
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

TEST_CASE ("Setup recalls settings in one undo step without changing Key, Threshold or Depth")
{
    using Catch::Matchers::WithinAbs;
    namespace ids = gate1::parameters;
    Editor host;
    auto& editor = dynamic_cast<gate1::PluginEditor&> (*host.editor);
    auto& selector = editor.footer().sourceSelector();
    auto& chip = selector.chip();
    CHECK (chip.isShowing());
    CHECK (selector.getLabel() == "Setup");
    CHECK (chip.getTitle() == "Setup");
    CHECK (host.parameter (ids::sourceId).getName (64) == "Gate Source");
    CHECK (staple::helpAt (&chip).title == "Setup");
    CHECK (staple::helpAt (&chip).text.contains ("Turns Lookahead off"));
    CHECK (chip.getButtonText() == "Drums");
    host.set (ids::thresholdId, -33.0f);
    host.set (ids::detectionSourceId, 1.0f);
    host.set (ids::rangeId, 18.0f);
    const int steps = host.processor.session().editHistory().undoSteps();
    chip.keyPressed (juce::KeyPress (juce::KeyPress::downKey));
    CHECK (chip.getButtonText() == "Drums");
    CHECK (host.processor.session().editHistory().undoSteps() == steps);

    chip.pick (static_cast<int> (gate1::Source::vocals));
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
    CHECK (host.value (ids::detectionSourceId) > 0.5f);
    CHECK_THAT (host.value (ids::rangeId), WithinAbs (18.0, 1e-3));
    CHECK_THAT (host.value (ids::thresholdId), WithinAbs (-33.0, 1e-3));
    CHECK (host.processor.session().editHistory().undoSteps() == steps + 1);
}

TEST_CASE ("Re-selecting the current Setup preserves custom settings and the redo step")
{
    namespace ids = gate1::parameters;
    Editor host;
    auto& chip = dynamic_cast<gate1::PluginEditor&> (*host.editor).footer().sourceSelector().chip();
    auto& history = host.processor.session().editHistory();
    host.set (ids::attackTrimId, 0.5f);
    host.set (ids::ratioId, 3.0f);
    host.set (ids::keyFilterSlopeId, 2.0f);
    host.set (ids::lookaheadOnId, 1.0f);
    host.set (ids::detectionSourceId, 1.0f);
    host.set (ids::gateModeId, 1.0f);
    const auto snapshot = [&] {
        std::vector<float> values;
        for (auto* parameter : host.processor.getParameters())
            values.push_back (parameter->getValue());
        return values;
    };
    const auto custom = snapshot();
    const int before = history.undoSteps();
    chip.pick (static_cast<int> (gate1::Source::vocals));
    REQUIRE (history.undoSteps() == before + 1);
    CHECK (host.value (ids::gateModeId) == 1.0f);
    CHECK (host.value (ids::detectionSourceId) == 1.0f);
    const auto vocals = snapshot();
    history.undo();
    REQUIRE (host.processor.heldSource() == gate1::Source::drums);
    REQUIRE (snapshot() == custom);
    // A menu may still show Vocals while Undo has already restored Drums.
    chip.pick (static_cast<int> (gate1::Source::drums));
    host.processor.chooseSource (gate1::Source::drums);
    CHECK (snapshot() == custom);
    CHECK (history.undoSteps() == before);
    history.redo();
    CHECK (snapshot() == vocals);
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
