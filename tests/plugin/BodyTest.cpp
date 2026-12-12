// The editor's body: the controls on every host parameter, Gate Ratio and Gate Knee dimmed in Duck, the expanded view,
// Key Listen, and the meters and graph following what the Gate does (the spec's Controls and Display and meters).

#include "Parameters.h"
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

TEST_CASE ("Every control in the spec's main view shows, on its host parameter")
{
    Editor host;
    for (const auto* id : { ids::thresholdId, ids::rangeId, ids::ratioId, ids::attackId, ids::holdId, ids::releaseId,
                            ids::keyHighPassId, ids::keyLowPassId })
    {
        CAPTURE (id);
        auto& knob = host.showing<staple::Knob> (host.parameter (id).getName (64));
        // A knob moves its own parameter, and nothing else.
        knob.setValue (knob.getMinimum(), juce::sendNotificationSync);
        CHECK_THAT (host.parameter (id).getValue(), WithinAbs (0.0, 1.0e-9));
    }
    for (const auto* title : { "Gate Mode", "Detection Source", "Key High-Pass", "Key Low-Pass", "Key Listen", "Expanded View",
                               "Level and Gain Reduction Graph", "Gate Gain Reduction" })
    {
        CAPTURE (title);
        host.showing<juce::Component> (title);
    }
    CHECK (host.findAll<plugkit::ui::OutputMeter> ([] (auto& m) { return m.isShowing(); }).size() == 1);
}

TEST_CASE ("The Key filters' buttons switch them on and off")
{
    Editor host;
    auto& body = bodyOf (host);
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

TEST_CASE ("The expanded view shows Gate Knee, Hysteresis and Gate Lookahead, and stays as the editor reopens")
{
    Editor host;
    auto& body = bodyOf (host);
    CHECK_FALSE (body.isExpanded());
    for (const auto* id : { ids::kneeId, ids::hysteresisId, ids::lookaheadId })
        CHECK_FALSE (body.knob (id).isShowing());
    CHECK_FALSE (body.lookaheadChip().isShowing());

    click (body.expandButton());
    host.settle();
    CHECK (body.isExpanded());
    for (const auto* id : { ids::kneeId, ids::hysteresisId, ids::lookaheadId })
    {
        CAPTURE (id);
        CHECK (body.knob (id).isShowing());
        // Inside the body, under the main row's knobs.
        CHECK (body.getLocalBounds().contains (body.getLocalArea (&body.knob (id), body.knob (id).getLocalBounds())));
        CHECK (body.getLocalArea (&body.knob (id), body.knob (id).getLocalBounds()).getY()
               > body.getLocalArea (&body.knob (ids::thresholdId), body.knob (ids::thresholdId).getLocalBounds()).getBottom());
    }
    CHECK (body.lookaheadChip().isShowing());
    CHECK (body.lookaheadChip().getButtonText() == "Lookahead Off");
    host.set (ids::lookaheadOnId, 1.0f);
    host.settleUntil ([&] { return body.lookaheadChip().getButtonText() == "Lookahead On"; });
    CHECK (body.lookaheadChip().getButtonText() == "Lookahead On");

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

TEST_CASE ("The editor's snapshots, for check.sh screens: the main view, and the expanded view in Duck with the Gate closing")
{
    Editor host;
    host.settleAnimations();
    harness::writeSnapshot (*host.editor, "editor");
    auto& body = bodyOf (host);
    body.setExpanded (true);
    host.set (ids::gateModeId, 1.0f);
    play (host, 0.001, 0.5);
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
