// The editor's body: Character, Threshold and Depth up front, the controls on every host parameter, the Gate Mode and
// Detection Source switches, the Gate Threshold line, the Depth handle and the Timing inset on the graph, Character
// moving Gate Attack, Gate Hold and Gate Release together, Gate Ratio and Gate Knee dimmed in Duck, the advanced row,
// Key Listen, the Gate's state in the graph's corner, and the meters and graph following what the Gate does (the
// spec's Controls and Display and meters).

#include "Parameters.h"
#include "Sources.h"
#include "PluginEditor.h"
#include "TemporaryProcessor.h"
#include "plugkit/test/EditorHarness.h"
#include "plugkit/ui/staple/Help.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <limits>
#include <numbers>

using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;
using Editor = harness::OpenEditor<host::TemporaryProcessor>;
namespace ids = gate1::parameters;

namespace
{

gate1::Body& bodyOf (Editor& host) { return dynamic_cast<gate1::PluginEditor&> (*host.editor).body(); }
// The footer's Advanced, which opens and closes the body's advanced row.
plugkit::ui::FooterAdvanced& advancedOf (Editor& host) { return dynamic_cast<gate1::PluginEditor&> (*host.editor).footer().advanced(); }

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

// The quickest closing the controls give: Character at Tight, Gate Release trimmed down all the way (10 ms on Drums).
void closeFast (Editor& host)
{
    host.set (ids::characterId, 0.0f);
    host.set (ids::releaseTrimId, static_cast<float> (gate1::trimLow));
}

} // namespace

TEST_CASE ("Up front: Character, Threshold and Depth on the slab, Gate Mode and the Timing inset on the graph; the rest waits in the advanced row")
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
    for (const auto* title : { "Gate Character", "Gate Mode", "Advanced controls", "Level and Gain Reduction Graph", "Gate Gain Reduction" })
    {
        CAPTURE (title);
        host.showing<juce::Component> (title);
    }
    host.settle();
    CHECK (body.thresholdControl().valueText() == juce::String::fromUTF8 ("\xe2\x88\x92") + "80.0 dB");
    CHECK (body.characterControl().valueText() == "Balanced");
    // Nothing else is in view until the footer's Advanced opens the row.
    CHECK_FALSE (body.keyFilterSlopeSwitch().isShowing());
    for (const auto* id : { ids::attackTrimId, ids::holdTrimId, ids::releaseTrimId, ids::ratioId, ids::keyHighPassId })
    {
        CAPTURE (id);
        CHECK_FALSE (body.knob (id).isShowing());
    }
    CHECK_FALSE (body.kneeRing().isShowing());
    CHECK_FALSE (body.keyHighPassButton().isShowing());
    // Gate Mode and the Timing inset sit on the graph.
    CHECK (body.levelGraph().getBounds().contains (body.gateModeSwitch().getBounds()));
    CHECK (body.levelGraph().getBounds().contains (body.timingInset().getBounds()));
    CHECK (body.depthLine().getBounds() == body.levelGraph().getBounds());
    CHECK (host.findAll<plugkit::ui::OutputMeter> ([] (auto& m) { return m.isShowing(); }).size() == 1);
}

TEST_CASE ("The advanced controls align their faces and labels around the hairline Knee ring")
{
    Editor host;
    auto& body = bodyOf (host);
    body.setExpanded (true);
    host.settle();
    using Icon = staple::Icon;
    auto& ratio = body.advancedKnob (ids::ratioId);
    const auto centre = body.getLocalArea (&ratio, ratio.knob().getBounds()).getCentreY();
    for (auto [id, glyph] : { std::pair { ids::attackTrimId, Icon::attack }, { ids::holdTrimId, Icon::lookahead },
                             { ids::releaseTrimId, Icon::release }, { ids::keyHighPassId, Icon::lowCut },
                             { ids::keyLowPassId, Icon::highCut }, { ids::ratioId, Icon::transients }, { ids::lookaheadId, Icon::lookahead } })
    {
        CAPTURE (id);
        auto& dial = body.advancedKnob (id);
        CHECK (dial.knob().getLook() == staple::Knob::Look::refined);
        CHECK (dial.knob().getGlyph() == glyph);
        CHECK (body.getLocalArea (&dial, dial.knob().getBounds()).getCentreY() == centre);
        CHECK (dial.getY() + dial.labelTop() == ratio.getY() + ratio.labelTop());
    }
    CHECK (body.kneeRing().getStyle() == staple::ParameterRing::Style::hairline);
    CHECK (body.keyFilterSlopeSwitch().getBounds().getCentreY() == centre);
    for (auto* power : { &body.keyHighPassButton(), &body.keyLowPassButton(), &body.lookaheadButton() })
    {
        CHECK (power->getIcon() == Icon::power);
        CHECK (power->getBounds().getCentreY() == centre);
    }
}

TEST_CASE ("In the advanced row, every other control moves its own host parameter")
{
    Editor host;
    auto& body = bodyOf (host);
    body.setExpanded (true);
    host.settle();
    for (const auto* id : { ids::attackTrimId, ids::holdTrimId, ids::releaseTrimId, ids::ratioId,
                            ids::keyHighPassId, ids::keyLowPassId, ids::lookaheadId })
    {
        CAPTURE (id);
        auto& knob = host.showing<staple::Knob> (host.parameter (id).getName (64));
        knob.setValue (knob.getMinimum(), juce::sendNotificationSync);
        CHECK_THAT (host.parameter (id).getValue(), WithinAbs (0.0, 1.0e-9));
    }
    // Gate Knee is on Gate Ratio's ring.
    auto& knee = body.kneeRing();
    CHECK (knee.isShowing());
    knee.setValue (knee.getMinimum(), juce::sendNotificationSync);
    CHECK_THAT (host.parameter (ids::kneeId).getValue(), WithinAbs (0.0, 1.0e-9));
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

TEST_CASE ("The main row reads Threshold and Depth to one decimal, as the Threshold Line's pill does, through ValueText")
{
    Editor host;
    auto& body = bodyOf (host);
    host.settle();
    const auto minus = juce::String::fromUTF8 ("\xe2\x88\x92");
    CHECK (body.thresholdControl().valueText() == minus + "40.0 dB");
    CHECK (body.depthControl().valueText() == minus + "40.0 dB");
    CHECK (gate1::readoutText (ids::kneeId, 6.0) == "6.0 dB");
    CHECK (gate1::readoutText (ids::keyLowPassId, 7000.0) == "7.00 kHz");
    CHECK (gate1::readoutText (ids::keyHighPassId, 150.0) == "150 Hz");
    CHECK (gate1::readoutText (ids::lookaheadId, 2.5) == "2.5 ms");
    CHECK (gate1::readoutText (ids::ratioId, 4.0) == "4:1");
    CHECK (gate1::readoutText (ids::ratioId, std::numeric_limits<double>::infinity()) == juce::String::fromUTF8 ("\xe2\x88\x9e") + ":1");
    CHECK (gate1::timeText (0.05) == "0.05 ms");
    CHECK (gate1::timeText (1200.0) == "1.20 s");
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
    CHECK (body.kneeRing().isEnabled());
    host.set (ids::gateModeId, 1.0f); // Duck
    host.settleUntil ([&] { return ! body.knob (ids::ratioId).isEnabled(); });
    CHECK_FALSE (body.knob (ids::ratioId).isEnabled());
    CHECK_FALSE (body.kneeRing().isEnabled());
    CHECK (body.knob (ids::rangeId).isEnabled());
    host.set (ids::gateModeId, 0.0f);
    host.settleUntil ([&] { return body.knob (ids::ratioId).isEnabled(); });
    CHECK (body.kneeRing().isEnabled());
}

TEST_CASE ("The footer's Advanced opens the advanced row above the main row, and it stays as the editor reopens")
{
    Editor host;
    auto& body = bodyOf (host);
    CHECK_FALSE (body.isExpanded());
    for (const auto* id : { ids::attackTrimId, ids::holdTrimId, ids::releaseTrimId, ids::ratioId, ids::lookaheadId })
        CHECK_FALSE (body.knob (id).isShowing());
    CHECK_FALSE (body.kneeRing().isShowing());
    CHECK_FALSE (body.lookaheadButton().isShowing());
    CHECK_FALSE (body.keyFilterSlopeSwitch().isShowing());
    const auto mainRowTop = body.getLocalArea (&body.knob (ids::thresholdId), body.knob (ids::thresholdId).getLocalBounds()).getY();
    const auto slabTop = body.controlSlab().getY();
    auto& advanced = advancedOf (host);
    CHECK_FALSE (advanced.isOpen());
    const auto advancedBounds = advanced.getBounds();

    click (advanced);
    host.settle();
    CHECK (body.isExpanded());
    CHECK (advanced.isOpen());
    // It stays put while the row opens.
    CHECK (advanced.getBounds() == advancedBounds);
    // Key Filter Slope sits in the Key filter group on the slab, centred on the knobs' faces; where the gate listens
    // is the footer's Key.
    CHECK (body.keyFilterSlopeSwitch().isShowing());
    CHECK (body.controlSlab().getBounds().contains (body.keyFilterSlopeSwitch().getBounds()));
    const auto attackFace = body.getLocalArea (&body.knob (ids::attackTrimId), body.knob (ids::attackTrimId).getLocalBounds()).getCentreY();
    CHECK (std::abs (body.keyFilterSlopeSwitch().getBounds().getCentreY() - attackFace) <= 1);
    CHECK (body.kneeRing().isShowing());
    for (const auto* id : { ids::attackTrimId, ids::holdTrimId, ids::releaseTrimId, ids::ratioId, ids::lookaheadId })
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
    CHECK (bodyOf (host).kneeRing().isShowing());
    CHECK (advancedOf (host).isOpen());

    // A second click closes it again.
    click (advancedOf (host));
    host.settle();
    CHECK_FALSE (bodyOf (host).isExpanded());
    CHECK_FALSE (advancedOf (host).isOpen());
    CHECK_FALSE (bodyOf (host).kneeRing().isShowing());

    // Opened or closed by the body, the footer's Advanced shows it at once, with no tick in between.
    bodyOf (host).setExpanded (true);
    CHECK (advancedOf (host).isOpen());
    bodyOf (host).setExpanded (false);
    CHECK_FALSE (advancedOf (host).isOpen());
    // A restored session opens it: the body follows on its tick, and the toggle with it.
    host.processor.setExpandedView (true);
    host.settleUntil ([&] { return bodyOf (host).kneeRing().isShowing(); });
    CHECK (advancedOf (host).isOpen());
}

TEST_CASE ("The slab has no side column: closed it floats centred around the main row alone, open only as much wider as the advanced row needs")
{
    Editor host;
    auto& body = bodyOf (host);
    auto& slab = body.controlSlab();
    const auto inBody = [&body] (juce::Component& c) { return body.getLocalArea (&c, c.getLocalBounds()); };
    const auto heroesArea = [&] { return inBody (body.characterControl()).getUnion (inBody (body.depthControl())); };
    const auto heroes = heroesArea();
    CHECK (inBody (body.characterControl()).getRight() <= inBody (body.thresholdControl()).getX());
    CHECK (inBody (body.thresholdControl()).getRight() <= inBody (body.depthControl()).getX());
    CHECK (inBody (body.thresholdControl()).getCentreX() == heroes.getCentreX());
    CHECK (body.thresholdControl().knob().paintFaceContent != nullptr);
    CHECK (body.characterControl().getExplicitFocusOrder() < body.thresholdControl().getExplicitFocusOrder());
    CHECK (body.thresholdControl().getExplicitFocusOrder() < body.depthControl().getExplicitFocusOrder());
    // Closed: centred under the graph, exactly plugkit's main panel slab for three knobs (staple::mainPanel), and the
    // three knobs centred on it with nothing else beside them.
    CHECK (std::abs (slab.getBounds().getCentreX() - body.getLocalBounds().getCentreX()) <= 1);
    CHECK (slab.getWidth() == staple::mainPanel::slabWidth (0, body.mainRow().idealWidth(), 0));
    CHECK (body.mainRow().idealWidth() == staple::mainPanel::heroesWidth (3));
    CHECK (std::abs (heroes.getCentreX() - slab.getBounds().getCentreX()) <= 1);
    CHECK (heroes.getWidth() == staple::mainPanel::heroesWidth (3));
    // Open: still floating centred, never the window's width (eq1's floating shape, plugkit's standard), the main row
    // still centred and where it was.
    click (advancedOf (host));
    host.settle();
    REQUIRE (body.isExpanded());
    CHECK (std::abs (slab.getBounds().getCentreX() - body.getLocalBounds().getCentreX()) <= 1);
    CHECK (slab.getX() > 0);
    CHECK (slab.getWidth() < body.getWidth());
    CHECK (heroesArea() == heroes);
    // The advanced row's groups spread evenly: as much space before Timing as after Detection, within rounding.
    const auto first = body.advancedKnob (ids::attackTrimId).getBounds();
    const auto last = body.advancedKnob (ids::lookaheadId).getBounds();
    const int before = first.getX() - (slab.getX() + staple::ControlSlab::paddingSide);
    const int after = slab.getRight() - staple::ControlSlab::paddingSide - last.getRight();
    CHECK (before >= 0);
    CHECK (std::abs (before - after) <= 2);
    // Only as wide as the advanced row: no spare width beside it.
    CHECK (before <= 2);
    // The advanced row's knobs keep plugkit's column width.
    CHECK (first.getWidth() == staple::tokens::layout::controlColumn);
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

TEST_CASE ("The Gate Mode switch picks its choice in one click, one undo step")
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
}

TEST_CASE ("The Key Filter Slope switch picks 12, 24 or 48 dB/oct for both key filters, one undo step")
{
    Editor host;
    auto& body = bodyOf (host);
    body.setExpanded (true);
    host.settle();
    auto& slope = body.keyFilterSlopeSwitch();
    CHECK (slope.chosen() == 0);
    CHECK (slope.segment (2).getTitle() == "48");
    CHECK (staple::helpAt (&slope.segment (1), &body).text == "How steep the key filters cut.");
    const int steps = host.processor.session().editHistory().undoSteps();
    click (slope.segment (2));
    host.settleUntil ([&] { return host.processor.heldSettings().keyFilterSlope > 40.0; });
    CHECK (juce::exactlyEqual (host.processor.heldSettings().keyFilterSlope, 48.0));
    CHECK (host.processor.session().editHistory().undoSteps() == steps + 1);
    // The host reads it with its unit.
    auto* parameter = host.processor.parameterState().getParameter (ids::keyFilterSlopeId);
    REQUIRE (parameter != nullptr);
    CHECK (parameter->getLabel() == "dB/oct");
    CHECK (parameter->getCurrentValueAsText() == "48");
    host.set (ids::keyFilterSlopeId, 1.0f);
    host.settleUntil ([&] { return slope.chosen() == 1; });
    CHECK (slope.segment (1).getToggleState());
}

TEST_CASE ("A session restored while the editor is open opens or closes the advanced row with it")
{
    Editor host;
    auto& body = bodyOf (host);
    CHECK_FALSE (body.isExpanded());
    juce::MemoryBlock state;
    {
        host::TemporaryProcessor other;
        other.setExpandedView (true);
        other.getStateInformation (state);
    }
    host.processor.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
    host.settleUntil ([&] { return body.isExpanded() && body.kneeRing().isShowing() && advancedOf (host).isOpen(); });
    CHECK (advancedOf (host).isOpen());
    CHECK (body.kneeRing().isShowing());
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

    // A double-click, as a host delivers it: two presses, the second with two clicks, which returns the default.
    for (const int clicks : { 1, 2 })
    {
        line.mouseDown (harness::mouseEvent (line, to, juce::ModifierKeys::leftButtonModifier, to, clicks));
        line.mouseUp (harness::mouseEvent (line, to, {}, to, clicks));
    }
    line.mouseDoubleClick (harness::mouseEvent (line, to, {}, to, 2));
    host.settle();
    CHECK_THAT (host.value (ids::thresholdId), WithinAbs (-40.0, 1e-3));
}

TEST_CASE ("Every control says what it does in the help strip, and its buttons pop up no tooltip of their own")
{
    // plugkit's one label system, eq1's: names under the controls, values in the Knob Readout, what each does in the
    // help strip under the footer (staple::setHelp). No State Light in the graph's corner (Pat, 2026-12-13).
    Editor host;
    auto& body = bodyOf (host);
    body.setExpanded (true);
    host.settle();
    const auto helpOf = [&body] (juce::Component& c) { return staple::helpAt (&c, &body); };
    CHECK (helpOf (body.thresholdControl().knob()).text == "Set the opening level. Drag the outer ring to adjust hysteresis.");
    CHECK (helpOf (body.depthControl().knob()).text == "Set the maximum attenuation in Gate or Duck mode.");
    CHECK (helpOf (body.characterControl().knob()).text.startsWith ("Move Attack, Hold and Release"));
    CHECK (helpOf (body.knob (ids::attackTrimId)).text == "Nudges the attack faster or slower from where Character sets it.");
    CHECK (helpOf (body.hysteresisRing()).text.endsWith ("below Threshold the signal must fall to close the gate."));
    CHECK (helpOf (body.knob (ids::lookaheadId)).text.endsWith ("Adds latency."));
    CHECK (helpOf (body.keyListenButton()).text == "Hear what the gate is listening to.");
    CHECK (helpOf (body.gateModeSwitch()).text.startsWith ("Gate cuts the gaps."));
    CHECK (helpOf (body.keyFilterSlopeSwitch()).text == "How steep the key filters cut.");
    for (auto* button : { &body.keyHighPassButton(), &body.keyLowPassButton(), &body.keyListenButton(), &body.lookaheadButton() })
        CHECK (button->getTooltip().isEmpty());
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
        CHECK (slab.getBounds().contains (body.getLocalArea (hero, hero->getLocalBounds())));
    // Every control on the slab is inside it.
    for (const auto* id : { ids::thresholdId, ids::rangeId, ids::ratioId, ids::attackTrimId, ids::holdTrimId, ids::releaseTrimId,
                            ids::keyHighPassId, ids::keyLowPassId })
    {
        CAPTURE (id);
        CHECK (slab.getBounds().contains (body.getLocalArea (&body.knob (id), body.knob (id).getLocalBounds())));
    }
    for (juce::Component* c : { static_cast<juce::Component*> (&body.keyHighPassButton()), static_cast<juce::Component*> (&body.keyLowPassButton()),
                                static_cast<juce::Component*> (&body.keyListenButton()), static_cast<juce::Component*> (&body.lookaheadButton()),
                                static_cast<juce::Component*> (&body.keyFilterSlopeSwitch()) })
        CHECK (slab.getBounds().contains (c->getBounds()));
    const auto centre = body.getLocalArea (&body.knob (ids::attackTrimId), body.knob (ids::attackTrimId).getLocalBounds()).getCentre();
    CHECK (body.getComponentAt (centre) != &slab);
}

TEST_CASE ("The Gain Reduction meter and the graph follow the Gate as it closes")
{
    Editor host;
    auto& body = bodyOf (host);
    closeFast (host);
    play (host, 0.001, 0.5); // -60 dB, under Gate Threshold: closed by Gate Range, 40 dB
    host.settleUntil ([&] { return body.gainReductionMeter().shownDb() > 20.0 && body.levelGraph().recordsTaken() > 0; });
    // The meter's scale runs to Gate Range's top, 90 dB, so 40 dB of Gain Reduction sits part way down, not pinned full.
    CHECK (body.gainReductionMeter().scaleDb() == gate1::parameterRanges::range.high);
    CHECK (body.gainReductionMeter().shownDb() > 20.0);
    CHECK_THAT (body.gainReductionMeter().position (40.0), WithinAbs (40.0 / 90.0, 1.0e-9));
    CHECK (body.gainReductionMeter().position (body.gainReductionMeter().shownDb()) < 0.5);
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
    host.set (ids::keyFilterSlopeId, 1.0f); // 24 dB/oct, so the shot shows a pick away from the default
    playHits (host, 4.0); // each hit over Gate Threshold ducks it by Gate Range
    host.settleUntil ([&] { return ! body.knob (ids::ratioId).isEnabled() && body.levelGraph().recordsTaken() > 0; });
    host.settleAnimations();
    harness::writeSnapshot (*host.editor, "editor-expanded-duck");
    CHECK (body.isExpanded());
}

TEST_CASE ("The editor's snapshot with Drums - Kick loaded and its release trimmed longer: Character on Kick's point")
{
    Editor host;
    auto& session = host.processor.session();
    const auto kick = "Drums" + juce::String::fromUTF8 (" \xe2\x80\x93 ") + "Kick";
    bool loaded = false;
    for (const auto& preset : session.presetLibrary().factoryPresets())
        if (preset.name == kick)
            loaded = session.loadPreset (preset.preset, preset.name);
    REQUIRE (loaded);
    auto& body = bodyOf (host);
    body.setExpanded (true);
    host.set (ids::releaseTrimId, 0.5f); // 80 ms to 160 ms
    host.settleUntil ([&] { return body.characterControl().valueText() == "Fairly tight"; });
    CHECK (body.advancedKnob (ids::releaseTrimId).valueText() == "160 ms");
    CHECK_THAT (body.characterControl().knob().getValue(), WithinAbs (0.3, 1.0e-6));
    CHECK (body.characterControl().valueText() == "Fairly tight");
    host.settleAnimations();
    harness::writeSnapshot (*host.editor, "editor-kick-trimmed");
}

TEST_CASE ("The editor's snapshot with drum hits playing: the graph and meters follow the Gate opening and closing")
{
    Editor host;
    host.set (ids::thresholdId, -40.0f);
    host.set (ids::rangeId, 40.0f);
    host.set (ids::characterId, 0.3f); // Drums - Kick's timing: an 80 ms release
    playHits (host, 4.0);
    auto& body = bodyOf (host);
    // The Gate closed on the floor between hits, by up to its Range.
    CHECK (body.gainReductionMeter().shownDb() > 0.0);
    harness::writeSnapshot (*host.editor, "editor-gating");
}

TEST_CASE ("Character moves Gate Attack, Gate Hold and Gate Release together along the Gate Source's path, and always reads where it sits")
{
    Editor host;
    auto& body = bodyOf (host);
    auto& character = body.characterControl().knob();
    CHECK_THAT (character.getValue(), WithinAbs (0.5, 1.0e-6));
    CHECK (body.characterControl().valueText() == "Balanced");
    const int steps = host.processor.session().editHistory().undoSteps();

    // The knob is Gate Character: a turn is one undo step, and the Gate's timing follows the path.
    {
        const juce::Slider::ScopedDragNotification turn (character);
        character.setValue (0.2, juce::sendNotificationSync);
        character.setValue (1.0, juce::sendNotificationSync);
    }
    host.settle();
    CHECK_THAT (host.value (ids::characterId), WithinAbs (1.0, 1.0e-6));
    const auto natural = gate1::timingAt (gate1::Source::drums, 1.0);
    const auto settings = host.processor.heldSettings();
    CHECK_THAT (settings.attackMs, WithinAbs (natural.attackMs, 1.0e-9));
    CHECK_THAT (settings.holdMs, WithinAbs (natural.holdMs, 1.0e-9));
    CHECK_THAT (settings.releaseMs, WithinAbs (natural.releaseMs, 1.0e-9));
    host.settleUntil ([&] { return body.characterControl().valueText() == "Natural"; });
    CHECK (body.characterControl().valueText() == "Natural");
    CHECK (host.processor.session().editHistory().undoSteps() == steps + 1);

    // The trims nudge the timing, and Character still reads where it sits: there is no "Custom".
    host.set (ids::characterId, 0.0f);
    host.set (ids::holdTrimId, 1.0f);
    host.settleUntil ([&] { return body.characterControl().valueText() == "Tight"; });
    CHECK (body.characterControl().valueText() == "Tight");
    CHECK_THAT (character.getValue(), WithinAbs (0.0, 1.0e-6));
    CHECK_THAT (host.processor.heldSettings().holdMs, WithinAbs (gate1::timingAt (gate1::Source::drums, 0.0).holdMs * 4.0, 1.0e-6));
    CHECK (body.characterControl().hintText().startsWith ("Move Attack, Hold and Release"));

    // A host moving Gate Character moves the knob.
    host.set (ids::characterId, 0.72f);
    host.settleUntil ([&] { return std::abs (character.getValue() - 0.72) < 1.0e-4; });
    CHECK_THAT (character.getValue(), WithinAbs (0.72, 1.0e-4));
}

TEST_CASE ("The advanced Timing knobs are trims: centred with none, each reads the time the Gate uses")
{
    Editor host;
    auto& body = bodyOf (host);
    body.setExpanded (true);
    host.settle();
    auto& attack = body.advancedKnob (ids::attackTrimId);
    auto& release = body.advancedKnob (ids::releaseTrimId);
    // Drums at Balanced: Drums - Snare's timing, 0.05 ms attack and 150 ms release.
    CHECK (attack.valueText() == "0.05 ms");
    CHECK (release.valueText() == "150 ms");
    CHECK_THAT (release.knob().getValue(), WithinAbs (0.0, 1.0e-9));

    // Halfway up the release trim: twice as long, from wherever Character is.
    release.knob().setValue (0.5, juce::sendNotificationSync);
    host.settle();
    CHECK_THAT (host.processor.heldSettings().releaseMs, WithinAbs (300.0, 1.0e-3));
    CHECK (release.valueText() == "300 ms");
    host.set (ids::characterId, 0.3f); // Drums - Kick's point: an 80 ms release, trimmed to 160
    host.settle();
    CHECK_THAT (host.processor.heldSettings().releaseMs, WithinAbs (160.0, 1.0e-3));

    // The host reads a trim as how many times it multiplies its time.
    auto& trim = host.parameter (ids::releaseTrimId);
    CHECK (trim.getCurrentValueAsText() == "x2.00");
    CHECK_THAT (trim.getValueForText ("x0.25"), WithinAbs (0.0, 1.0e-6));
    CHECK_THAT (trim.getValueForText ("x1.00"), WithinAbs (0.5, 1.0e-6));

    // A trim stops at the time's range: Drums' Natural release 800 ms, four times, is 3200 ms, inside 4000.
    host.set (ids::characterId, 1.0f);
    host.set (ids::releaseTrimId, 1.0f);
    host.settle();
    CHECK_THAT (host.processor.heldSettings().releaseMs, WithinAbs (3200.0, 1.0e-3));
    host.set (ids::attackTrimId, -1.0f);
    host.set (ids::characterId, 0.0f);
    host.settle();
    CHECK_THAT (host.processor.heldSettings().attackMs, WithinAbs (gate1::parameterRanges::attack.low, 1.0e-9)); // 0.02 / 4, kept at 0.01
}

TEST_CASE ("Dragging the Depth handle down deepens Gate Range, one undo step, and a double-click resets it")
{
    Editor host;
    auto& depth = bodyOf (host).depthLine();
    REQUIRE (depth.getHeight() > 100);
    REQUIRE (depth.handleCentre().has_value());
    const auto from = *depth.handleCentre();
    // -40 dB Gate Threshold, 40 dB down: -80 dB, under the 60 dB scale, so it rests just above the graph's faded edge.
    CHECK_THAT (from.y, WithinAbs (static_cast<float> (depth.getHeight()) - gate1::Body::depthFloorFromBottom, 0.01));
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

    // A double-click, as a host delivers it: two presses, the second with two clicks, which returns the default.
    for (const int clicks : { 1, 2 })
    {
        depth.mouseDown (harness::mouseEvent (depth, to, juce::ModifierKeys::leftButtonModifier, to, clicks));
        depth.mouseUp (harness::mouseEvent (depth, to, {}, to, clicks));
    }
    depth.mouseDoubleClick (harness::mouseEvent (depth, to, {}, to, 2));
    host.settle();
    CHECK_THAT (host.value (ids::rangeId), WithinAbs (40.0, 1e-3));
}

TEST_CASE ("The Timing inset's handles drag the Gate's attack, hold and release by their trims, one undo step each")
{
    Editor host;
    auto& timing = bodyOf (host).timingInset();
    const auto plot = timing.plotArea();
    const float third = plot.getWidth() / 3.0f;
    // Each handle sits along its third by its time, as a time knob turns: log for attack and release.
    const auto settings = host.processor.heldSettings();
    const auto logShare = [] (double ms, gate1::ParameterRange r) { return static_cast<float> (std::log (ms / r.low) / std::log (r.high / r.low)); };
    juce::NormalisableRange<double> hold { gate1::parameterRanges::hold.low, gate1::parameterRanges::hold.high };
    hold.setSkewForCentre (50.0);
    for (const auto& [which, share, startX] :
         { std::tuple { std::size_t { 0 }, logShare (settings.attackMs, gate1::parameterRanges::attack), plot.getX() },
           std::tuple { std::size_t { 1 }, static_cast<float> (hold.convertTo0to1 (settings.holdMs)), plot.getX() + third },
           std::tuple { std::size_t { 2 }, logShare (settings.releaseMs, gate1::parameterRanges::release), plot.getX() + 2.0f * third } })
    {
        const auto centre = timing.handleCentre (which);
        CHECK_THAT (centre.x, WithinAbs (startX + std::max (0.04f, share) * third, 0.5));
        CHECK (timing.hitTest (juce::roundToInt (centre.x), juce::roundToInt (centre.y)));
    }
    // Only the handles take the mouse.
    CHECK_FALSE (timing.hitTest (juce::roundToInt (plot.getCentreX()), juce::roundToInt (plot.getBottom()) + 20));

    // About a tenth of a third to the right, in whole pixels as the mouse moves: the release's share up by that, so
    // 150 ms times 800 to that power (5 to 4000 ms, log).
    const float dx = std::round (third * 0.1f);
    const double expected = 150.0 * std::pow (800.0, static_cast<double> (dx / third));
    const int steps = host.processor.session().editHistory().undoSteps();
    const auto from = timing.handleCentre (std::size_t { 2 });
    const juce::Point<float> to { from.x + dx, from.y };
    timing.mouseDown (harness::mouseEvent (timing, from, juce::ModifierKeys::leftButtonModifier, from));
    timing.mouseDrag (harness::mouseEvent (timing, to, juce::ModifierKeys::leftButtonModifier, from));
    timing.mouseUp (harness::mouseEvent (timing, to, {}, from));
    host.settle();
    CHECK_THAT (host.processor.heldSettings().releaseMs, WithinRel (expected, 0.01));
    CHECK_THAT (host.value (ids::releaseTrimId), WithinAbs (std::log (expected / 150.0) / std::log (gate1::trimBase), 0.01));
    CHECK_THAT (host.value (ids::characterId), WithinAbs (0.5, 1.0e-6)); // Character stays where it is
    CHECK (host.processor.session().editHistory().undoSteps() == steps + 1);

    // Dragging far past where the trim runs out stops at four times.
    const auto now = timing.handleCentre (std::size_t { 2 });
    timing.mouseDown (harness::mouseEvent (timing, now, juce::ModifierKeys::leftButtonModifier, now));
    timing.mouseDrag (harness::mouseEvent (timing, { now.x + third, now.y }, juce::ModifierKeys::leftButtonModifier, now));
    timing.mouseUp (harness::mouseEvent (timing, { now.x + third, now.y }, {}, now));
    host.settle();
    CHECK_THAT (host.processor.heldSettings().releaseMs, WithinRel (600.0, 1.0e-4));

    // A double-click takes the trim off.
    const auto end = timing.handleCentre (std::size_t { 2 });
    timing.mouseDoubleClick (harness::mouseEvent (timing, end, juce::ModifierKeys::leftButtonModifier, end));
    host.settle();
    CHECK_THAT (host.value (ids::releaseTrimId), WithinAbs (0.0, 1e-6));
    CHECK_THAT (host.processor.heldSettings().releaseMs, WithinRel (150.0, 1.0e-6));
}

TEST_CASE ("Hysteresis is on Threshold's ring, hanging below its pointer, and sets its own parameter")
{
    Editor host;
    auto& body = bodyOf (host);
    host.settle();
    auto& ring = body.hysteresisRing();
    CHECK (ring.isShowing());
    CHECK (ring.getTitle() == "Hysteresis");
    auto& dial = body.thresholdControl().knob();
    const auto lane = dial.getFaceCentre().translated (0, -dial.getFaceRadius() - staple::ParameterRing::offset);
    const auto edge = harness::mouseEvent (dial, lane, {}, lane);
    dial.mouseEnter (edge);
    CHECK (body.closeLine().controlHighlighted);
    CHECK_FALSE (body.thresholdLine().controlHighlighted);
    dial.mouseExit (edge);
    CHECK_FALSE (body.closeLine().controlHighlighted);
    CHECK (ring.getPlacement() == staple::RangeRing::Placement::belowValue);
    CHECK (ring.getBounds() == body.thresholdControl().knob().getBounds());
    CHECK (body.thresholdControl().knob().getExplicitFocusOrder() < ring.getExplicitFocusOrder());

    host.set (ids::thresholdId, -40.0f);
    host.set (ids::hysteresisId, 6.0f);
    host.settle();
    CHECK (ring.rangeEnds (body.thresholdControl().knob().getValue(), ring.getValue()) == juce::Range<double> (-46.0, -40.0));
    CHECK (ring.ringValue().startsWith ("6"));

    ring.setValue (ring.getMaximum(), juce::sendNotificationSync);
    CHECK_THAT (host.parameter (ids::hysteresisId).getValue(), WithinAbs (1.0, 1.0e-6));
    CHECK_THAT (host.value (ids::thresholdId), WithinAbs (-40.0, 1.0e-3));
}

TEST_CASE ("The graph's dashed close line sits Hysteresis under the Threshold line, and dragging it sets Hysteresis")
{
    Editor host;
    auto& body = bodyOf (host);
    auto& close = body.closeLine();
    CHECK (close.getBounds() == body.levelGraph().getBounds());
    // The knobs are the controls for a screen reader and Tab; the lines on the graph are for the mouse.
    CHECK_FALSE (close.getWantsKeyboardFocus());
    host.set (ids::thresholdId, -30.0f);
    host.set (ids::hysteresisId, 6.0f);
    host.settle();
    const float h = static_cast<float> (close.getHeight());
    CHECK_THAT (close.lineY(), WithinAbs (h * 36.0f / 60.0f, 0.5));
    REQUIRE (close.handleCentre().has_value());
    const auto at = *close.handleCentre();
    CHECK (std::abs (at.x - body.thresholdLine().handleCentre().x) >= 2.0f * plugkit::ui::ThresholdLine::hitRadius);

    // Down by a sixtieth of the height for each dB: 3 dB down, 3 dB more Hysteresis, one undo step, Threshold unmoved.
    const int steps = host.processor.session().editHistory().undoSteps();
    const juce::Point<float> to { at.x, at.y + h * 3.0f / 60.0f };
    close.mouseDown (harness::mouseEvent (close, at, juce::ModifierKeys::leftButtonModifier, at));
    close.mouseDrag (harness::mouseEvent (close, to, juce::ModifierKeys::leftButtonModifier, at));
    close.mouseUp (harness::mouseEvent (close, to, {}, at));
    host.settle();
    CHECK_THAT (host.value (ids::hysteresisId), WithinAbs (9.0, 0.2));
    CHECK_THAT (host.value (ids::thresholdId), WithinAbs (-30.0, 1.0e-3));
    CHECK (host.processor.session().editHistory().undoSteps() == steps + 1);
    // The ring reads the same value.
    CHECK_THAT (body.hysteresisRing().getValue(), WithinAbs (host.value (ids::hysteresisId), 1.0e-3));
}

TEST_CASE ("Gate Knee is on Gate Ratio's ring, filled from the sweep's start, and sets its own parameter")
{
    Editor host;
    auto& body = bodyOf (host);
    body.setExpanded (true);
    host.settle();
    auto& ring = body.kneeRing();
    auto& ratio = body.knob (ids::ratioId);
    CHECK (ring.isShowing());
    CHECK (ring.getTitle() == host.parameter (ids::kneeId).getName (64));
    CHECK (ring.getFill() == staple::ParameterRing::Fill::fromStart);
    CHECK (ring.getParentComponent() == ratio.getParentComponent());
    CHECK (ring.getBounds() == ratio.getBounds());
    CHECK (staple::helpAt (&ring, &body).text.contains ("softens the edge at the threshold."));
    // Ratio's knob no longer has a Knee beside it: the Detection group holds Ratio and Lookahead.
    CHECK (host.findAll<staple::Knob> ([&] (auto& k) { return k.isShowing() && k.getTitle() == host.parameter (ids::kneeId).getName (64); }).empty());

    ring.setValue (ring.getMaximum(), juce::sendNotificationSync);
    CHECK_THAT (host.parameter (ids::kneeId).getValue(), WithinAbs (1.0, 1.0e-6));
    const auto ratioBefore = host.value (ids::ratioId);
    ring.setValue (6.0, juce::sendNotificationSync);
    CHECK_THAT (host.value (ids::kneeId), WithinAbs (6.0, 1.0e-3));
    CHECK_THAT (host.value (ids::ratioId), WithinAbs (ratioBefore, 1.0e-6));
    CHECK (ring.ringValue().startsWith ("6"));
}
