// The editor's body: Threshold, Depth and Character up front, the controls on every host parameter, the Gate Mode and
// Detection Source switches, the Gate Threshold line, the Depth handle and the Timing inset on the graph, Character
// moving Gate Attack, Gate Hold and Gate Release together, Gate Ratio and Gate Knee dimmed in Duck, the advanced row,
// Key Listen, the Gate's state in the graph's corner, and the meters and graph following what the Gate does (the
// spec's Controls and Display and meters).

#include "Parameters.h"
#include "Sources.h"
#include "PluginEditor.h"
#include "TemporaryProcessor.h"
#include "plugkit/test/EditorHarness.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <numbers>

using Catch::Matchers::WithinAbs;
using Editor = harness::OpenEditor<host::TemporaryProcessor>;
namespace ids = gate1::parameters;

namespace
{

gate1::Body& bodyOf (Editor& host) { return dynamic_cast<gate1::PluginEditor&> (*host.editor).body(); }

// Plays seconds of a stereo 1 kHz sine of amplitude through the processor, with its Sidechain silent.
void play (Editor& host, double amplitude, double seconds)
{
    host.processor.prepareToPlay (48000.0, 480);
    juce::AudioBuffer<float> buffer (host.processor.getTotalNumInputChannels(), 480);
    juce::MidiBuffer midi;
    for (int block = 0, n = 0; block < static_cast<int> (seconds * 100); ++block)
    {
        buffer.clear();
        for (int i = 0; i < 480; ++i, ++n)
            for (int ch = 0; ch < 2; ++ch)
                buffer.setSample (ch, i, static_cast<float> (amplitude * std::sin (2.0 * std::numbers::pi * 1000.0 * n / 48000.0)));
        host.processor.processBlock (buffer, midi);
    }
}

// Plays seconds of drum-like hits, as a host would in real time: every 0.4 s a 1 kHz tone at -6 dBFS that dies away
// over a few tenths of a second, over a quiet floor of noise at about -66 dBFS, so the graph shows the Gate opening
// and closing. Each 20 ms block lets the editor's timers run, so the graph takes its levels as they come.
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

// A press and a release at the centre of target, as the mouse makes them (Button's own are protected).
void click (juce::Component& target)
{
    const auto at = target.getLocalBounds().toFloat().getCentre();
    target.mouseDown (harness::mouseEvent (target, at, juce::ModifierKeys::leftButtonModifier, at));
    target.mouseUp (harness::mouseEvent (target, at, {}, at));
}

} // namespace

TEST_CASE ("Up front: Threshold, Depth and Character on the slab, Gate Mode and the Timing inset on the graph; the rest waits in the advanced row")
{
    Editor host;
    auto& body = bodyOf (host);
    // The main row's two knobs on their host parameters.
    for (const auto* id : { ids::thresholdId, ids::rangeId })
    {
        CAPTURE (id);
        auto& knob = host.showing<staple::Knob> (host.parameter (id).getName (64));
        CHECK (&knob == &body.knob (id));
        knob.setValue (knob.getMinimum(), juce::sendNotificationSync);
        CHECK_THAT (host.parameter (id).getValue(), WithinAbs (0.0, 1.0e-9));
    }
    for (const auto* title : { "Gate Character", "Gate Mode", "Show advanced", "Level and Gain Reduction Graph", "Gate Gain Reduction" })
    {
        CAPTURE (title);
        host.showing<juce::Component> (title);
    }
    host.settle();
    CHECK (body.thresholdControl().valueText() == juce::String::fromUTF8 ("\xe2\x88\x92") + "80 dB");
    CHECK (body.characterControl().valueText() == "Balanced");
    // Nothing else is in view until Show advanced opens the row.
    CHECK_FALSE (body.detectionSourceSwitch().isShowing());
    for (const auto* id : { ids::attackId, ids::holdId, ids::releaseId, ids::ratioId, ids::kneeId, ids::keyHighPassId })
    {
        CAPTURE (id);
        CHECK_FALSE (body.knob (id).isShowing());
    }
    CHECK_FALSE (body.keyHighPassButton().isShowing());
    // Gate Mode and the Timing inset sit on the graph.
    CHECK (body.levelGraph().getBounds().contains (body.gateModeSwitch().getBounds()));
    CHECK (body.levelGraph().getBounds().contains (body.timingInset().getBounds()));
    CHECK (body.depthLine().getBounds() == body.levelGraph().getBounds());
    CHECK (host.findAll<plugkit::ui::OutputMeter> ([] (auto& m) { return m.isShowing(); }).size() == 1);
}

TEST_CASE ("In the advanced row, every other control moves its own host parameter")
{
    Editor host;
    auto& body = bodyOf (host);
    body.setExpanded (true);
    host.settle();
    for (const auto* id : { ids::attackId, ids::holdId, ids::releaseId, ids::ratioId, ids::kneeId, ids::hysteresisId,
                            ids::keyHighPassId, ids::keyLowPassId, ids::lookaheadId })
    {
        CAPTURE (id);
        auto& knob = host.showing<staple::Knob> (host.parameter (id).getName (64));
        knob.setValue (knob.getMinimum(), juce::sendNotificationSync);
        CHECK_THAT (host.parameter (id).getValue(), WithinAbs (0.0, 1.0e-9));
    }
    for (const auto* title : { "Key High-Pass", "Key Low-Pass", "Key Listen", "Gate Lookahead On" })
    {
        CAPTURE (title);
        host.showing<juce::Component> (title);
    }
    // A filter switched off reads Off.
    CHECK (body.advancedKnob (ids::keyHighPassId).valueText() == "Off");
    host.set (ids::keyHighPassOnId, 1.0f);
    host.settle();
    CHECK (body.advancedKnob (ids::keyHighPassId).valueText() == "20 Hz");
}

TEST_CASE ("The Key filters' buttons switch them on and off")
{
    Editor host;
    auto& body = bodyOf (host);
    body.setExpanded (true); // they are in the advanced row
    host.settle();
    CHECK_FALSE (body.keyHighPassButton().getToggleState());
    click (body.keyHighPassButton());
    host.settleUntil ([&] { return host.value (ids::keyHighPassOnId) > 0.5f; });
    CHECK_THAT (host.value (ids::keyHighPassOnId), WithinAbs (1.0, 1.0e-9));
    host.set (ids::keyLowPassOnId, 1.0f);
    host.settleUntil ([&] { return body.keyLowPassButton().getToggleState(); });
    CHECK (body.keyLowPassButton().getToggleState());
}

TEST_CASE ("Duck dims Gate Ratio and Gate Knee, which do nothing in it")
{
    Editor host;
    auto& body = bodyOf (host);
    CHECK (body.knob (ids::ratioId).isEnabled());
    CHECK (body.knob (ids::kneeId).isEnabled());
    host.set (ids::gateModeId, 1.0f); // Duck
    host.settleUntil ([&] { return ! body.knob (ids::ratioId).isEnabled(); });
    CHECK_FALSE (body.knob (ids::ratioId).isEnabled());
    CHECK_FALSE (body.knob (ids::kneeId).isEnabled());
    CHECK (body.knob (ids::rangeId).isEnabled());
    host.set (ids::gateModeId, 0.0f);
    host.settleUntil ([&] { return body.knob (ids::ratioId).isEnabled(); });
    CHECK (body.knob (ids::kneeId).isEnabled());
}

TEST_CASE ("Show advanced opens the advanced row above the main row, and it stays as the editor reopens")
{
    Editor host;
    auto& body = bodyOf (host);
    CHECK_FALSE (body.isExpanded());
    for (const auto* id : { ids::attackId, ids::holdId, ids::releaseId, ids::ratioId, ids::kneeId, ids::hysteresisId, ids::lookaheadId })
        CHECK_FALSE (body.knob (id).isShowing());
    CHECK_FALSE (body.lookaheadButton().isShowing());
    CHECK_FALSE (body.detectionSourceSwitch().isShowing());
    const auto mainRowTop = body.getLocalArea (&body.knob (ids::thresholdId), body.knob (ids::thresholdId).getLocalBounds()).getY();
    const auto slabTop = body.controlSlab().getY();

    click (body.expandButton());
    host.settle();
    CHECK (body.isExpanded());
    CHECK (body.expandButton().getButtonText() == "Hide advanced");
    CHECK (body.detectionSourceSwitch().isShowing());
    CHECK (body.controlSlab().getBounds().contains (body.detectionSourceSwitch().getBounds()));
    for (const auto* id : { ids::attackId, ids::holdId, ids::releaseId, ids::ratioId, ids::kneeId, ids::hysteresisId, ids::lookaheadId })
    {
        CAPTURE (id);
        CHECK (body.knob (id).isShowing());
        // On the slab, in a row above the main row's knobs: the slab grows upwards and the main row stays put.
        const auto area = body.getLocalArea (&body.knob (id), body.knob (id).getLocalBounds());
        CHECK (body.controlSlab().getBounds().contains (area));
        CHECK (area.getBottom() < body.getLocalArea (&body.knob (ids::thresholdId), body.knob (ids::thresholdId).getLocalBounds()).getY());
    }
    CHECK (body.getLocalArea (&body.knob (ids::thresholdId), body.knob (ids::thresholdId).getLocalBounds()).getY() == mainRowTop);
    CHECK (body.controlSlab().getY() < slabTop);
    CHECK (body.lookaheadButton().isShowing());
    CHECK_FALSE (body.lookaheadButton().getToggleState());
    host.set (ids::lookaheadOnId, 1.0f);
    host.settleUntil ([&] { return body.lookaheadButton().getToggleState() && body.knob (ids::lookaheadId).isEnabled(); });
    CHECK (body.lookaheadButton().getToggleState());
    // Gate Lookahead's knob is dim while its switch is off.
    CHECK (body.knob (ids::lookaheadId).isEnabled());
    click (body.lookaheadButton());
    host.settleUntil ([&] { return host.value (ids::lookaheadOnId) < 0.5f && ! body.knob (ids::lookaheadId).isEnabled(); });
    CHECK_FALSE (body.knob (ids::lookaheadId).isEnabled());

    host.editor.reset (host.processor.createEditor());
    host.editor->addToDesktop (0);
    host.editor->setVisible (true);
    CHECK (bodyOf (host).isExpanded());
    CHECK (bodyOf (host).knob (ids::kneeId).isShowing());
}

TEST_CASE ("The Key Listen button plays the key, and shows Key Listen as the processor holds it")
{
    Editor host;
    auto& body = bodyOf (host);
    body.setExpanded (true); // they are in the advanced row
    host.settle();
    CHECK_FALSE (body.keyListenButton().getToggleState());
    click (body.keyListenButton());
    host.settle();
    CHECK (host.processor.keyListen());
    CHECK (host.processor.heldSettings().keyListen);
    host.processor.setKeyListen (false);
    host.settleUntil ([&] { return ! body.keyListenButton().getToggleState(); });
    CHECK_FALSE (body.keyListenButton().getToggleState());
}

TEST_CASE ("The Threshold line sits at Gate Threshold on the graph's scale")
{
    Editor host;
    auto& line = bodyOf (host).thresholdLine();
    CHECK (line.getBounds() == bodyOf (host).levelGraph().getBounds());
    REQUIRE (line.position().has_value());
    CHECK_THAT (*line.position(), WithinAbs (40.0 / 60.0, 1e-6)); // the -40 dB default
    host.set (ids::thresholdId, -30.0f);
    host.settleUntil ([&] { return line.position() && std::abs (*line.position() - 0.5f) < 1e-4f; });
    CHECK_THAT (*line.position(), WithinAbs (0.5, 1e-4));
    // Under the graph's 60 dB scale, it shows no line.
    host.set (ids::thresholdId, -70.0f);
    host.settleUntil ([&] { return ! line.position().has_value(); });
    CHECK_FALSE (line.position().has_value());
}

TEST_CASE ("The Gate Mode and Detection Source switches pick their choice in one click, one undo step")
{
    Editor host;
    auto& body = bodyOf (host);
    auto& mode = body.gateModeSwitch();
    CHECK (mode.chosen() == 0);
    CHECK (mode.segment (0).getToggleState());
    CHECK (mode.segment (1).getTitle() == "Duck");
    const int steps = host.processor.session().editHistory().undoSteps();
    click (mode.segment (1));
    host.settleUntil ([&] { return host.value (ids::gateModeId) > 0.5f; });
    CHECK (host.value (ids::gateModeId) > 0.5f);
    CHECK (mode.chosen() == 1);
    CHECK (mode.segment (1).getToggleState());
    CHECK_FALSE (mode.segment (0).getToggleState());
    CHECK (host.processor.session().editHistory().undoSteps() == steps + 1);
    // And it follows the host.
    host.set (ids::detectionSourceId, 1.0f);
    host.settleUntil ([&] { return body.detectionSourceSwitch().chosen() == 1; });
    CHECK (body.detectionSourceSwitch().segment (1).getToggleState());
}

TEST_CASE ("Dragging the Threshold line moves Gate Threshold, one undo step, and a double-click resets it")
{
    Editor host;
    auto& line = bodyOf (host).thresholdLine();
    REQUIRE (line.getHeight() > 100);
    const float y = *line.position() * static_cast<float> (line.getHeight());
    const float x = static_cast<float> (line.getWidth()) * 0.6f;
    // It takes the mouse on the line and its pill only, so the rest of the graph stays clickable.
    CHECK (line.hitTest (juce::roundToInt (x), juce::roundToInt (y)));
    CHECK_FALSE (line.hitTest (juce::roundToInt (x), juce::roundToInt (y) + 40));
    CHECK (line.pillBounds().getCentreY() > y - 1.0f);
    CHECK (line.pillBounds().getCentreY() < y + 1.0f);

    const int steps = host.processor.session().editHistory().undoSteps();
    const juce::Point<float> from { x, y };
    // Up by a sixth of the height: 10 dB on the 60 dB scale.
    const juce::Point<float> to { x, y - static_cast<float> (line.getHeight()) / 6.0f };
    line.mouseDown (harness::mouseEvent (line, from, juce::ModifierKeys::leftButtonModifier, from));
    line.mouseDrag (harness::mouseEvent (line, to, juce::ModifierKeys::leftButtonModifier, from));
    line.mouseUp (harness::mouseEvent (line, to, {}, from));
    host.settle();
    CHECK_THAT (host.value (ids::thresholdId), WithinAbs (-30.0, 0.2));
    CHECK (host.processor.session().editHistory().undoSteps() == steps + 1);

    line.mouseDoubleClick (harness::mouseEvent (line, to, juce::ModifierKeys::leftButtonModifier, to));
    host.settle();
    CHECK_THAT (host.value (ids::thresholdId), WithinAbs (-40.0, 1e-3));
}

TEST_CASE ("The graph's corner reads what the Gate is doing")
{
    Editor host;
    auto& body = bodyOf (host);
    CHECK (body.stateText() == "Open");
    host.set (ids::releaseId, 5.0f);
    play (host, 0.001, 0.5); // -60 dB, under Gate Threshold
    host.settleUntil ([&] { return body.stateText() == "Closed"; });
    CHECK (body.stateText() == "Closed");
    host.set (ids::gateModeId, 1.0f);
    host.settleUntil ([&] { return body.stateText() == "Ducking"; });
    CHECK (body.stateText() == "Ducking");
    host.set (ids::globalBypassId, 1.0f);
    host.settleUntil ([&] { return body.stateText() == "Bypassed"; });
    CHECK (body.stateText() == "Bypassed");
}

TEST_CASE ("The slab lets clicks through to its controls, and sits inside the body")
{
    Editor host;
    auto& body = bodyOf (host);
    body.setExpanded (true);
    host.settle();
    auto& slab = body.controlSlab();
    CHECK (body.getLocalBounds().contains (slab.getBounds()));
    for (auto* hero : { &body.thresholdControl(), &body.depthControl(), &body.characterControl() })
        CHECK (slab.getBounds().contains (hero->getBounds()));
    CHECK (slab.getBounds().contains (body.expandButton().getBounds()));
    // Every control on the slab is inside it.
    for (const auto* id : { ids::thresholdId, ids::rangeId, ids::ratioId, ids::attackId, ids::holdId, ids::releaseId,
                            ids::keyHighPassId, ids::keyLowPassId })
    {
        CAPTURE (id);
        CHECK (slab.getBounds().contains (body.getLocalArea (&body.knob (id), body.knob (id).getLocalBounds())));
    }
    for (juce::Component* c : { static_cast<juce::Component*> (&body.keyHighPassButton()), static_cast<juce::Component*> (&body.keyLowPassButton()),
                                static_cast<juce::Component*> (&body.keyListenButton()), static_cast<juce::Component*> (&body.lookaheadButton()),
                                static_cast<juce::Component*> (&body.detectionSourceSwitch()) })
        CHECK (slab.getBounds().contains (c->getBounds()));
    const auto centre = body.getLocalArea (&body.knob (ids::attackId), body.knob (ids::attackId).getLocalBounds()).getCentre();
    CHECK (body.getComponentAt (centre) != &slab);
}

TEST_CASE ("The Gain Reduction meter and the graph follow the Gate as it closes")
{
    Editor host;
    auto& body = bodyOf (host);
    host.set (ids::releaseId, 5.0f);
    play (host, 0.001, 0.5); // -60 dB, under Gate Threshold: closed by Gate Range, 40 dB
    host.settleUntil ([&] { return body.gainReductionMeter().shownDb() > 20.0 && body.levelGraph().recordsTaken() > 0; });
    // The meter's scale is 24 dB (plugkit's): deeper Gain Reduction shows it full, and reads its true value.
    CHECK (body.gainReductionMeter().shownDb() > 20.0);
    CHECK_THAT (plugkit::ui::GainReductionMeter::position (body.gainReductionMeter().shownDb()), WithinAbs (1.0, 1.0e-9));
    REQUIRE (body.levelGraph().recordsTaken() > 0);
    const auto newest = body.levelGraph().levelsAgo (0);
    CHECK_THAT (newest.gainReductionDb, WithinAbs (40.0, 0.1));
    // A run's peak: within a dB and a half under the sine's, as 16 samples hold a third of its cycle.
    CHECK (newest.inputDb <= -60.0 + 1e-6);
    CHECK (newest.inputDb > -61.5);
}

TEST_CASE ("The Output Meter reads the output after Output Gain, and a restored session puts out its Clip Lights")
{
    Editor host;
    host.set (ids::outputGainId, 12.0f);
    play (host, 0.5, 0.5); // -6 dBFS, +12 dB: over full scale
    // The Output Meter lights them as it reads the Output Level, on the editor's tick.
    host.settleUntil ([&] { return host.processor.isClipLit (0) && host.processor.isClipLit (1); });
    CHECK (host.processor.isClipLit (0));
    CHECK (host.processor.isClipLit (1));
    CHECK (host.processor.outputLevelChannels() == 2);

    juce::MemoryBlock state;
    host.processor.getStateInformation (state);
    host.processor.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
    CHECK_FALSE (host.processor.isClipLit (0));
    CHECK_FALSE (host.processor.isClipLit (1));
}

TEST_CASE ("The editor's snapshots, for check.sh screens: the main view, and the expanded view in Duck with the Gate ducking")
{
    Editor host;
    host.settleAnimations();
    harness::writeSnapshot (*host.editor, "editor");
    auto& body = bodyOf (host);
    body.setExpanded (true);
    host.set (ids::gateModeId, 1.0f);
    playHits (host, 4.0); // each hit over Gate Threshold ducks it by Gate Range
    host.settleUntil ([&] { return ! body.knob (ids::ratioId).isEnabled() && body.levelGraph().recordsTaken() > 0; });
    host.settleAnimations();
    harness::writeSnapshot (*host.editor, "editor-expanded-duck");
    CHECK (body.isExpanded());
}

TEST_CASE ("The editor's snapshot with drum hits playing: the graph and meters follow the Gate opening and closing")
{
    Editor host;
    host.set (ids::thresholdId, -40.0f);
    host.set (ids::rangeId, 40.0f);
    host.set (ids::releaseId, 80.0f);
    playHits (host, 4.0);
    auto& body = bodyOf (host);
    // The Gate closed on the floor between hits, by up to its Range.
    CHECK (body.gainReductionMeter().shownDb() > 0.0);
    harness::writeSnapshot (*host.editor, "editor-gating");
}

TEST_CASE ("Character moves Gate Attack, Gate Hold and Gate Release together along the Gate Source's range, one undo step")
{
    Editor host;
    auto& body = bodyOf (host);
    auto& character = body.characterControl().knob();
    CHECK_THAT (character.getValue(), WithinAbs (0.5, 1.0e-6));
    const int steps = host.processor.session().editHistory().undoSteps();

    // A drag, as the knob makes one.
    character.onDragStart();
    character.setValue (0.0, juce::sendNotificationSync);
    character.setValue (1.0, juce::sendNotificationSync);
    character.onDragEnd();
    host.settle();
    const auto natural = gate1::settingsOf (gate1::Source::drums).natural;
    CHECK_THAT (host.value (ids::attackId), WithinAbs (natural.attackMs, natural.attackMs * 0.01));
    CHECK_THAT (host.value (ids::holdId), WithinAbs (natural.holdMs, natural.holdMs * 0.01));
    CHECK_THAT (host.value (ids::releaseId), WithinAbs (natural.releaseMs, natural.releaseMs * 0.01));
    CHECK (body.characterControl().valueText() == "Natural");
    CHECK (host.processor.session().editHistory().undoSteps() == steps + 1);

    // A change outside a drag (the keys, a double-click) is one undo step of its own.
    character.setValue (0.0, juce::sendNotificationSync);
    host.settle();
    CHECK_THAT (host.value (ids::attackId), WithinAbs (0.5, 0.01));
    CHECK (body.characterControl().valueText() == "Tight");
    CHECK (host.processor.session().editHistory().undoSteps() == steps + 2);

    // Turning one of the timing knobs on its own takes Character off its range.
    host.set (ids::holdId, 900.0f);
    host.settleUntil ([&] { return body.characterControl().valueText() == "Custom"; });
    CHECK (body.characterControl().valueText() == "Custom");
    CHECK (body.characterControl().hintText() == "Advanced timing in use");
}

TEST_CASE ("Dragging the Depth handle down deepens Gate Range, one undo step, and a double-click resets it")
{
    Editor host;
    auto& depth = bodyOf (host).depthLine();
    REQUIRE (depth.getHeight() > 100);
    REQUIRE (depth.handleCentre().has_value());
    const auto from = *depth.handleCentre();
    // -40 dB Gate Threshold, 40 dB down: -80 dB, under the 60 dB scale, so it rests just above the graph's faded edge.
    CHECK_THAT (from.y, WithinAbs (static_cast<float> (depth.getHeight()) - gate1::DepthLine::lowestFromBottom, 0.01));
    host.set (ids::rangeId, 10.0f);
    host.settleUntil ([&] { return std::abs (depth.floorY() - static_cast<float> (depth.getHeight()) * 50.0f / 60.0f) < 0.5f; });
    const auto at = *depth.handleCentre();
    CHECK_THAT (at.y, WithinAbs (static_cast<float> (depth.getHeight()) * 50.0f / 60.0f, 0.5));
    CHECK (depth.hitTest (juce::roundToInt (at.x), juce::roundToInt (at.y)));
    CHECK_FALSE (depth.hitTest (juce::roundToInt (at.x) - 200, juce::roundToInt (at.y) - 60));

    const int steps = host.processor.session().editHistory().undoSteps();
    // Down by a twelfth of the height: 5 dB deeper on the 60 dB scale.
    const juce::Point<float> to { at.x, at.y + static_cast<float> (depth.getHeight()) / 12.0f };
    depth.mouseDown (harness::mouseEvent (depth, at, juce::ModifierKeys::leftButtonModifier, at));
    depth.mouseDrag (harness::mouseEvent (depth, to, juce::ModifierKeys::leftButtonModifier, at));
    depth.mouseUp (harness::mouseEvent (depth, to, {}, at));
    host.settle();
    CHECK_THAT (host.value (ids::rangeId), WithinAbs (15.0, 0.2));
    CHECK (host.processor.session().editHistory().undoSteps() == steps + 1);

    depth.mouseDoubleClick (harness::mouseEvent (depth, to, juce::ModifierKeys::leftButtonModifier, to));
    host.settle();
    CHECK_THAT (host.value (ids::rangeId), WithinAbs (40.0, 1e-3));
}

TEST_CASE ("The Timing inset's handles drag Gate Attack, Gate Hold and Gate Release, one undo step each")
{
    Editor host;
    auto& timing = bodyOf (host).timingInset();
    const auto plot = timing.plotArea();
    const float third = plot.getWidth() / 3.0f;
    // Each handle sits along its third by its parameter's travel, as its knob turns.
    for (const auto& [which, id, startX] : { std::tuple { gate1::TimingInset::Handle::attack, ids::attackId, plot.getX() },
                                             std::tuple { gate1::TimingInset::Handle::hold, ids::holdId, plot.getX() + third },
                                             std::tuple { gate1::TimingInset::Handle::release, ids::releaseId, plot.getX() + 2.0f * third } })
    {
        CAPTURE (id);
        const auto centre = timing.handleCentre (which);
        CHECK_THAT (centre.x, WithinAbs (startX + host.parameter (id).getValue() * third, 0.5));
        CHECK (timing.hitTest (juce::roundToInt (centre.x), juce::roundToInt (centre.y)));
    }
    // Only the handles take the mouse.
    CHECK_FALSE (timing.hitTest (juce::roundToInt (plot.getCentreX()), juce::roundToInt (plot.getBottom()) + 20));

    auto& release = host.parameter (ids::releaseId);
    const float before = release.getValue();
    const int steps = host.processor.session().editHistory().undoSteps();
    const auto from = timing.handleCentre (gate1::TimingInset::Handle::release);
    const juce::Point<float> to { from.x + third * 0.1f, from.y };
    timing.mouseDown (harness::mouseEvent (timing, from, juce::ModifierKeys::leftButtonModifier, from));
    timing.mouseDrag (harness::mouseEvent (timing, to, juce::ModifierKeys::leftButtonModifier, from));
    timing.mouseUp (harness::mouseEvent (timing, to, {}, from));
    host.settle();
    CHECK_THAT (release.getValue(), WithinAbs (before + 0.1f, 0.01));
    CHECK (host.processor.session().editHistory().undoSteps() == steps + 1);

    const auto now = timing.handleCentre (gate1::TimingInset::Handle::release);
    timing.mouseDoubleClick (harness::mouseEvent (timing, now, juce::ModifierKeys::leftButtonModifier, now));
    host.settle();
    CHECK_THAT (host.value (ids::releaseId), WithinAbs (100.0, 1e-3));
}
