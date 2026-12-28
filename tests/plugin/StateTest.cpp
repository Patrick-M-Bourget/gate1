#include "Parameters.h"
#include "TemporaryProcessor.h"
#include "plugkit/test/EditorHarness.h"
#include "plugkit/ui/PresetSettings.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>
#include <utility>

namespace
{

float value (juce::AudioProcessor& processor, const juce::String& id)
{
    for (auto* p : processor.getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p); ranged != nullptr && ranged->getParameterID() == id)
            return ranged->convertFrom0to1 (ranged->getValue());
    FAIL ("No host parameter has the ID " << id);
    return 0.0f;
}

void set (juce::AudioProcessor& processor, const juce::String& id, float plain)
{
    for (auto* p : processor.getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p); ranged != nullptr && ranged->getParameterID() == id)
            ranged->setValueNotifyingHost (ranged->convertTo0to1 (plain));
}

} // namespace

TEST_CASE ("A saved session restores every parameter in a new instance")
{
    namespace ids = gate1::parameters;
    const juce::ScopedJuceInitialiser_GUI juce;
    // Each parameter away from its default, at a value its travel holds exactly enough to survive the round trip.
    const std::pair<const char*, float> values[] = {
        { ids::gateModeId, 1.0f },         { ids::thresholdId, -52.5f },     { ids::rangeId, 72.0f },
        { ids::ratioId, 3.0f },            { ids::attackId, 0.5f },          { ids::holdId, 250.0f },
        { ids::releaseId, 750.0f },        { ids::kneeId, 9.0f },            { ids::hysteresisId, 3.5f },
        { ids::lookaheadOnId, 1.0f },      { ids::lookaheadId, 4.5f },       { ids::detectionSourceId, 1.0f },
        { ids::keyHighPassOnId, 1.0f },    { ids::keyHighPassId, 180.0f },   { ids::keyLowPassOnId, 1.0f },
        { ids::keyLowPassId, 6000.0f },    { ids::keyFilterSlopeId, 2.0f },  { ids::outputGainId, -7.5f },
        { ids::outputPanId, -40.0f },     { ids::panModeId, 1.0f },        { ids::phaseInvertId, 1.0f },     { ids::autoGainId, 1.0f },
        { ids::globalBypassId, 1.0f }, { "input_gain", -3.0f }, { "input_pan", 50.0f }, { "mix", 37.0f }, { ids::styleId, 4.0f },
    };
    host::TemporaryProcessor saved;
    for (const auto& [id, plain] : values)
        set (saved, id, plain);
    juce::MemoryBlock state;
    saved.getStateInformation (state);

    host::TemporaryProcessor restored;
    restored.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
    for (const auto& [id, plain] : values)
    {
        CAPTURE (id);
        CHECK_THAT (value (restored, id), Catch::Matchers::WithinRel (plain, 1.0e-5f));
    }
    // Every host parameter is in the list above.
    CHECK (restored.getParameters().size() == static_cast<int> (std::size (values)));
}

TEST_CASE ("Saved sessions ignore legacy Advanced flags and preserve the gate settings")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor saved;
    set (saved, gate1::parameters::thresholdId, -23.5f);
    set (saved, gate1::parameters::attackId, 0.25f);
    juce::MemoryBlock state;
    saved.getStateInformation (state);
    auto xml = juce::AudioProcessor::getXmlFromBinary (state.getData(), static_cast<int> (state.getSize()));
    REQUIRE (xml != nullptr);
    CHECK_FALSE (xml->hasAttribute ("advanced"));
    for (const char* old : { "open", "closed" })
    {
        xml->setAttribute ("advanced", old);
        juce::MemoryBlock data;
        juce::AudioProcessor::copyXmlToBinary (*xml, data);
        host::TemporaryProcessor restored;
        restored.setStateInformation (data.getData(), static_cast<int> (data.getSize()));
        CHECK_FALSE (restored.session().saved().hasProperty ("advanced"));
        CHECK_FALSE (restored.session().presetState().hasProperty ("advanced"));
        REQUIRE (restored.getParameters().size() == saved.getParameters().size());
        for (auto* param : saved.getParameters())
        {
            const int index = param->getParameterIndex();
            CAPTURE (index);
            CHECK_THAT (restored.getParameters()[index]->getValue(), Catch::Matchers::WithinAbs (param->getValue(), 1.0e-6f));
        }
    }
}

TEST_CASE ("Gate Ratio reaches the hard gate exactly, and reads and writes it as infinity")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor processor;
    auto* ratio = processor.parameterState().getParameter (gate1::parameters::ratioId);
    REQUIRE (ratio != nullptr);
    CHECK (std::isinf (value (processor, gate1::parameters::ratioId)));
    CHECK (ratio->getValue() == 1.0f);
    CHECK (ratio->getText (1.0f, 100) == juce::String (juce::CharPointer_UTF8 ("\xe2\x88\x9e")));
    CHECK (ratio->getValueForText ("inf") == 1.0f);
    CHECK_THAT (ratio->getValueForText ("1.5"), Catch::Matchers::WithinAbs (0.0f, 1.0e-6f));
    CHECK_THAT (ratio->getValueForText ("2"), Catch::Matchers::WithinAbs (0.25f, 1.0e-6f));
    CHECK (processor.heldSettings().ratio == std::numeric_limits<double>::infinity());
}

TEST_CASE ("A state of another plugin's type changes nothing")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor processor;
    set (processor, gate1::parameters::outputGainId, 3.0f);
    juce::MemoryBlock other;
    juce::AudioProcessor::copyXmlToBinary (juce::XmlElement ("not_gate1"), other);
    processor.setStateInformation (other.getData(), static_cast<int> (other.getSize()));
    CHECK_THAT (value (processor, gate1::parameters::outputGainId), Catch::Matchers::WithinAbs (3.0f, 1.0e-4f));
}

TEST_CASE ("Every Factory Preset is bundled, and Default preserves Output Gain")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor processor;
    set (processor, gate1::parameters::outputGainId, 6.0f);
    auto& session = processor.session();
    const auto factory = session.presetLibrary().factoryPresets();
    // One bundled for each file in presets/factory.
    CHECK (factory.size()
           == static_cast<size_t> (juce::File (GATE1_FACTORY_PRESETS).getNumberOfChildFiles (juce::File::findFiles, "*.gate1preset")));
    const auto found = std::find_if (factory.begin(), factory.end(), [] (const auto& preset) { return preset.name == "Default"; });
    REQUIRE (found != factory.end());
    REQUIRE (session.loadPreset (found->preset, found->name));
    CHECK_THAT (value (processor, gate1::parameters::outputGainId), Catch::Matchers::WithinAbs (6.0f, 1.e-4f));
    CHECK (session.loadedPresetName() == "Default");
}

TEST_CASE ("Global Bypass is plugkit's, so Presets and A/B sides leave it out")
{
    CHECK (juce::String (gate1::parameters::globalBypassId) == plugkit::ui::globalBypassId);
}

TEST_CASE ("Version 2 preset and A/B snapshots retain their effective times as independent milliseconds")
{
    using Catch::Matchers::WithinRel;
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor processor;
    auto& session = processor.session();
    const auto legacy = juce::ValueTree::fromXml (R"(
        <gate1 version="2">
            <PARAM id="gate_source" value="1"/>
            <PARAM id="gate_character" value="0.4"/>
            <PARAM id="gate_attack_trim" value="0.5"/>
            <PARAM id="gate_hold_trim" value="-1"/>
            <PARAM id="gate_release_trim" value="1"/>
        </gate1>)");
    REQUIRE (session.loadPreset (legacy, "Expander"));
    const auto checkExpander = [&] {
        const auto settings = processor.heldSettings();
        CHECK_THAT (settings.attackMs, WithinRel (4.0, 1.0e-5));
        CHECK_THAT (settings.holdMs, WithinRel (12.5, 1.0e-5));
        CHECK_THAT (settings.releaseMs, WithinRel (1000.0, 1.0e-5));
    };
    checkExpander();
    auto saved = legacy.createCopy();
    saved.appendChild (juce::ValueTree::fromXml (R"(
        <ABCompare active="A">
            <Side>
                <PARAM id="gate_source" value="3"/>
                <PARAM id="gate_character" value="0.5"/>
            </Side>
        </ABCompare>)"), nullptr);
    auto loaded = juce::ValueTree ("LoadedPreset", { { "name", "Expander" }, { "side", "A" } });
    for (const auto& setting : legacy)
        loaded.appendChild (setting.createCopy(), nullptr);
    saved.getChildWithName ("ABCompare").appendChild (loaded, nullptr);
    REQUIRE (session.restore (saved));
    checkExpander();
    CHECK (session.loadedPresetName() == "Expander");
    CHECK_FALSE (session.isLoadedPresetModified());
    session.selectCompareSide (plugkit::ui::CompareSide::B);
    CHECK_THAT (processor.heldSettings().attackMs, WithinRel (1.0, 1.0e-5));
    CHECK_THAT (processor.heldSettings().holdMs, WithinRel (60.0, 1.0e-5));
    CHECK_THAT (processor.heldSettings().releaseMs, WithinRel (250.0, 1.0e-5));
    const auto current = session.saved();
    CHECK (static_cast<int> (current.getProperty ("version")) == gate1::PluginProcessor::stateVersion);
    CHECK_FALSE (current.toXmlString().contains ("gate_source"));
    CHECK_FALSE (current.toXmlString().contains ("gate_character"));
    CHECK_FALSE (current.toXmlString().contains ("_trim"));
}

TEST_CASE ("Old sessions restore Classic even over Drums and new sessions keep Style on both sides")
{
    namespace ids = gate1::parameters;
    using plugkit::ui::CompareSide;
    using plugkit::dynamics::GateStyle;
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor processor;
    auto& session = processor.session();
    set (processor, ids::styleId, 2.0f);
    REQUIRE (session.restore (juce::ValueTree::fromXml ("<gate1 version='3'/>")));
    CHECK (processor.heldSettings().style == GateStyle::Classic);
    set (processor, ids::styleId, 2.0f);
    session.selectCompareSide (CompareSide::B);
    set (processor, ids::styleId, 3.0f);
    const auto saved = session.saved();
    REQUIRE (session.restore (saved));
    CHECK (processor.heldSettings().style == GateStyle::Vocal);
    session.selectCompareSide (CompareSide::A);
    CHECK (processor.heldSettings().style == GateStyle::Drums);
}

TEST_CASE ("All legacy Sources retain their first knot, logarithmic midpoint and next knot in Classic")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor processor;
    struct Segment { int index; double end, attack, hold, release, nextAttack, nextHold, nextRelease; };
    const Segment segments[] {
        { 0, 0.3, 0.02, 15, 40, 0.05, 30, 80 },
        { 1, 0.4, 0.5, 20, 100, 2, 50, 250 },
        { 2, 0.25, 0.05, 5, 20, 0.1, 10, 40 },
        { 3, 0.5, 0.2, 15, 60, 1, 60, 250 }
    };
    for (const auto& s : segments)
        for (const double t : { 0.0, 0.5, 1.0 })
        {
            CAPTURE (s.index, t);
            set (processor, gate1::parameters::styleId, 2.0f);
            auto legacy = juce::ValueTree ("gate1", { { "version", 2 } });
            legacy.appendChild (juce::ValueTree ("PARAM", { { "id", "gate_source" }, { "value", s.index } }), nullptr);
            legacy.appendChild (juce::ValueTree ("PARAM", { { "id", "gate_character" }, { "value", t * s.end } }), nullptr);
            REQUIRE (processor.session().loadPreset (legacy, "Legacy"));
            const auto settings = processor.heldSettings();
            const auto expected = [t] (double a, double b) { return t < 0.25 ? a : t > 0.75 ? b : std::sqrt (a * b); };
            CHECK (settings.style == plugkit::dynamics::GateStyle::Classic);
            CHECK_THAT (settings.attackMs, Catch::Matchers::WithinRel (expected (s.attack, s.nextAttack), 1.0e-5));
            CHECK_THAT (settings.holdMs, Catch::Matchers::WithinAbs (expected (s.hold, s.nextHold), 0.006));
            CHECK_THAT (settings.releaseMs, Catch::Matchers::WithinRel (expected (s.release, s.nextRelease), 1.0e-5));
        }
}
