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
        { ids::sourceId, 2.0f },           { ids::gateModeId, 1.0f },         { ids::thresholdId, -52.5f },     { ids::rangeId, 72.0f },
        { ids::ratioId, 3.0f },            { ids::characterId, 0.25f },      { ids::attackTrimId, -0.5f },
        { ids::holdTrimId, 0.25f },        { ids::releaseTrimId, 0.75f },    { ids::kneeId, 9.0f },
        { ids::hysteresisId, 3.5f },
        { ids::lookaheadOnId, 1.0f },      { ids::lookaheadId, 4.5f },       { ids::detectionSourceId, 1.0f },
        { ids::keyHighPassOnId, 1.0f },    { ids::keyHighPassId, 180.0f },   { ids::keyLowPassOnId, 1.0f },
        { ids::keyLowPassId, 6000.0f },    { ids::keyFilterSlopeId, 2.0f },  { ids::outputGainId, -7.5f },
        { ids::outputPanId, -40.0f },     { ids::panModeId, 1.0f },        { ids::phaseInvertId, 1.0f },     { ids::autoGainId, 1.0f },
        { ids::globalBypassId, 1.0f },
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

TEST_CASE ("A saved session reopens with the advanced row as it was left, and an older one with it closed")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const auto roundTrip = [] (bool open) {
        host::TemporaryProcessor saved;
        saved.setExpandedView (open);
        juce::MemoryBlock state;
        saved.getStateInformation (state);
        host::TemporaryProcessor restored;
        restored.setExpandedView (! open);
        restored.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
        return restored.expandedView();
    };
    CHECK (roundTrip (true));
    CHECK_FALSE (roundTrip (false));

    // A session saved before the advanced row was saved has no such property: it opens closed.
    host::TemporaryProcessor saved;
    saved.setExpandedView (true);
    juce::MemoryBlock state;
    saved.getStateInformation (state);
    auto xml = juce::AudioProcessor::getXmlFromBinary (state.getData(), static_cast<int> (state.getSize()));
    REQUIRE (xml != nullptr);
    REQUIRE (xml->hasAttribute ("advanced"));
    xml->removeAttribute ("advanced");
    juce::MemoryBlock older;
    juce::AudioProcessor::copyXmlToBinary (*xml, older);
    host::TemporaryProcessor restored;
    restored.setExpandedView (true);
    restored.setStateInformation (older.getData(), static_cast<int> (older.getSize()));
    CHECK_FALSE (restored.expandedView());
}

TEST_CASE ("Whether the advanced row is open is in no Preset, and loading one leaves it")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor processor;
    processor.setExpandedView (true);
    const auto preset = processor.session().presetState();
    CHECK_FALSE (preset.hasProperty ("advanced"));
    processor.setExpandedView (false);
    REQUIRE (processor.session().loadPreset (preset, "Mine"));
    CHECK_FALSE (processor.expandedView());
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

TEST_CASE ("Every Factory Preset is bundled, and Default loads with Output Gain at 0 dB")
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
    CHECK (value (processor, gate1::parameters::outputGainId) == 0.0f);
    CHECK (session.loadedPresetName() == "Default");
}

TEST_CASE ("Global Bypass is plugkit's, so Presets and A/B sides leave it out")
{
    CHECK (juce::String (gate1::parameters::globalBypassId) == plugkit::ui::globalBypassId);
}
