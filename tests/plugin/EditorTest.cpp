#include "Parameters.h"
#include "PluginEditor.h"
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
             &bar.inputReadout(), &bar.keySelector(), &bar.styleSelector(), &bar.modeSelector(),
             &bar.ahead.readout, &bar.outputReadout(), &bar.uiScaleMenu() })
    {
        CAPTURE (item->getName(), item->getX(), item->getWidth());
        CHECK (item->isShowing());
        CHECK (bar.getLocalBounds().contains (item->getBounds()));
        CHECK (item->getHeight() == footer::itemHeight);
        if (previous != nullptr)
        {
            const auto gap = item->getX() - previous->getRight();
            CHECK (gap >= 4);
            if (item != &bar.styleSelector())
                CHECK (gap <= footer::gap);
            CHECK (item->getExplicitFocusOrder() > previous->getExplicitFocusOrder());
        }
        previous = item;
    }
    CHECK (bar.inputReadout().getX() == footer::inset);
    CHECK (bar.keySelector().getX() == bar.inputReadout().getRight() + footer::gap);
    CHECK (bar.uiScaleMenu().getRight() == bar.getWidth() - footer::inset);
    for (auto* selector : { &bar.keySelector(), &bar.styleSelector(), &bar.modeSelector() })
        CHECK (selector->getWidth() == selector->getIdealWidth());
    CHECK (bar.modeSelector().getLabel() == "Mode");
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
    const int aheadX = bar.ahead.readout.getX();
    auto& power = editor.header().globalBypass().button();
    const auto at = power.getLocalBounds().toFloat().getCentre();
    power.mouseDown (harness::mouseEvent (power, at, juce::ModifierKeys::leftButtonModifier, at));
    power.mouseUp (harness::mouseEvent (power, at, {}, at));
    host.settleUntil ([&] { return host.value (gate1::parameters::globalBypassId) > 0.5f && editor.header().globalBypass().isBypassed(); });
    CHECK (host.value (gate1::parameters::globalBypassId) > 0.5f);
    CHECK (editor.header().globalBypass().isBypassed());
    CHECK (bar.ahead.readout.getX() == aheadX);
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

TEST_CASE ("Every control says what it does in the help strip, hidden panels' too")
{
    Editor host;
    INFO (staple::describeControlsWithoutHelp (*host.editor, true));
    CHECK (staple::controlsWithoutHelp (*host.editor, true).empty());
}

TEST_CASE ("Style follows host automation and undo, preserves Attack and is inactive in Duck")
{
    namespace ids = gate1::parameters;
    Editor host;
    auto& editor = dynamic_cast<gate1::PluginEditor&> (*host.editor);
    auto& selector = editor.footer().styleSelector();
    auto& chip = selector.chip();
    host.settle();
    REQUIRE (chip.getButtonText() == "Classic");
    const auto menu = chip.menu();
    REQUIRE (menu.getNumItems() == 6);
    juce::PopupMenu::MenuItemIterator items (menu);
    for (const auto* label : { "Classic", "Clean", "Drums", "Vocal", "Guitar", "Bass" })
    {
        REQUIRE (items.next());
        CHECK (items.getItem().text.startsWith (label + juce::String (" (")));
    }
    const auto attack = host.value (ids::attackId);
    chip.pick (2);
    REQUIRE (host.settleUntil ([&] { return chip.getButtonText() == "Drums" && editor.body().timingInset().riseAt; }));
    CHECK (host.processor.heldSettings().style == plugkit::dynamics::GateStyle::Drums);
    CHECK (editor.body().timingInset().riseAt (0.5f) == 0.875f);
    CHECK (host.value (ids::attackId) == attack);
    host.processor.session().editHistory().undo();
    REQUIRE (host.settleUntil ([&] { return chip.getButtonText() == "Classic"; }));
    host.set (ids::styleId, 5.0f);
    REQUIRE (host.settleUntil ([&] { return chip.getButtonText() == "Bass"; }));
    host.set (ids::gateModeId, 1.0f);
    REQUIRE (host.settleUntil ([&] { return ! chip.isEnabled(); }));
    host.set (ids::gateModeId, 0.0f);
    REQUIRE (host.settleUntil ([&] { return chip.isEnabled(); }));
    CHECK (chip.getButtonText() == "Bass");
}
