// The Factory Presets (presets/factory, the spec's Factory presets, with Guitar – High Gain and Bass – Noise added for
// guitar and bass noise gating): each loads and sets every host parameter it
// names to the value it holds, and every other one to its default, so loading one never leaves a setting behind.
// Each sets the Gate Source its category names (Mix – Duck Under Voice: Vocals, the voice it ducks under), so the
// footer's Source chip reads it.

#include "Parameters.h"
#include "Sources.h"
#include "TemporaryProcessor.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <cmath>
#include <map>

using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;
namespace ids = gate1::parameters;

namespace
{

juce::RangedAudioParameter* parameter (juce::AudioProcessor& processor, const juce::String& id)
{
    for (auto* p : processor.getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p); ranged != nullptr && ranged->getParameterID() == id)
            return ranged;
    return nullptr;
}

float plainValue (const juce::RangedAudioParameter& p) { return p.convertFrom0to1 (p.getValue()); }
float plainDefault (const juce::RangedAudioParameter& p) { return p.convertFrom0to1 (p.getDefaultValue()); }

// Each PARAM a Preset holds, by its ID.
std::map<juce::String, float> settingsOf (const juce::ValueTree& preset)
{
    std::map<juce::String, float> settings;
    for (const auto& child : preset)
        if (child.hasType ("PARAM"))
            settings[child.getProperty ("id").toString()] = static_cast<float> (child.getProperty ("value").toString().getDoubleValue());
    return settings;
}

// Moves every host parameter but Global Bypass off its default, so a load that leaves one alone shows.
void moveEverything (juce::AudioProcessor& processor)
{
    for (auto* p : processor.getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p); ranged != nullptr && ranged->getParameterID() != ids::globalBypassId)
            ranged->setValueNotifyingHost (ranged->getDefaultValue() < 0.5f ? 0.9f : 0.1f);
}

} // namespace

TEST_CASE ("The ten Factory Presets are bundled, named Category – Name but Default")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor processor;
    juce::StringArray names;
    for (const auto& p : processor.session().presetLibrary().factoryPresets())
        names.add (p.name);
    names.sort (false);
    const auto dash = juce::String::fromUTF8 (" \xe2\x80\x93 ");
    juce::StringArray expected { "Default",
                                 "Bass" + dash + "Noise",
                                 "Guitar" + dash + "High Gain",
                                 "Drums" + dash + "Kick",
                                 "Drums" + dash + "Snare",
                                 "Drums" + dash + "Toms",
                                 "Guitar" + dash + "Noise",
                                 "Mix" + dash + "Duck Under Voice",
                                 "Vocals" + dash + "Expander",
                                 "Vocals" + dash + "Spoken Voice" };
    expected.sort (false);
    CHECK (names == expected);
}

TEST_CASE ("Every Factory Preset loads and restores each parameter exactly, and the rest to their defaults")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor processor;
    auto& session = processor.session();
    const auto factory = session.presetLibrary().factoryPresets();
    REQUIRE (factory.size() == 10);
    for (const auto& preset : factory)
    {
        CAPTURE (preset.name);
        const auto settings = settingsOf (preset.preset);
        // Every setting names a host parameter, inside its range, and never Global Bypass, which no Preset holds.
        for (const auto& [id, value] : settings)
        {
            CAPTURE (id);
            const auto* p = parameter (processor, id);
            REQUIRE (p != nullptr);
            CHECK (id != juce::String (ids::globalBypassId));
            const auto range = p->getNormalisableRange();
            CHECK (value >= range.start);
            CHECK (value <= range.end);
        }

        moveEverything (processor);
        REQUIRE (session.loadPreset (preset.preset, preset.name));
        CHECK (session.loadedPresetName() == preset.name);
        for (auto* raw : processor.getParameters())
        {
            auto* p = dynamic_cast<juce::RangedAudioParameter*> (raw);
            if (p == nullptr || p->getParameterID() == ids::globalBypassId)
                continue;
            CAPTURE (p->getParameterID());
            const auto found = settings.find (p->getParameterID());
            const float expected = found != settings.end() ? found->second : plainDefault (*p);
            const float loaded = plainValue (*p);
            if (std::isinf (expected))
                CHECK (std::isinf (loaded));
            else if (std::abs (expected) < 1.0e-9f)
                CHECK_THAT (loaded, WithinAbs (0.0, 1.0e-6));
            else
                CHECK_THAT (loaded, WithinRel (expected, 1.0e-5f));
            // And the host shows the value the file holds.
            CHECK (p->getCurrentValueAsText() == p->getText (p->convertTo0to1 (expected), 64));
        }
    }
}

TEST_CASE ("Duck Under Voice ducks on the Sidechain, and the drum Presets that switch Lookahead on report its latency")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor processor;
    auto& session = processor.session();
    const auto dash = juce::String::fromUTF8 (" \xe2\x80\x93 ");
    for (const auto& preset : session.presetLibrary().factoryPresets())
    {
        CAPTURE (preset.name);
        REQUIRE (session.loadPreset (preset.preset, preset.name));
        processor.prepareToPlay (48000.0, 512);
        const bool duck = preset.name == "Mix" + dash + "Duck Under Voice";
        CHECK_THAT (plainValue (*parameter (processor, ids::gateModeId)), WithinAbs (duck ? 1.0 : 0.0, 1.0e-9));
        CHECK_THAT (plainValue (*parameter (processor, ids::detectionSourceId)), WithinAbs (duck ? 1.0 : 0.0, 1.0e-9));
        const bool lookahead = preset.name == "Drums" + dash + "Kick" || preset.name == "Drums" + dash + "Snare";
        CHECK (processor.getLatencySamples() == (lookahead ? 480 : 0));
        processor.releaseResources();
    }
}

TEST_CASE ("The guitar and bass noise gates close fully and fast on the noise between notes, without chattering")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor processor;
    auto& session = processor.session();
    const auto dash = juce::String::fromUTF8 (" \xe2\x80\x93 ");
    for (const auto* name : { "Guitar", "Bass" })
    {
        const auto wanted = juce::String (name) + dash + "Noise";
        CAPTURE (wanted);
        bool found = false;
        for (const auto& preset : session.presetLibrary().factoryPresets())
            if (preset.name == wanted)
            {
                found = true;
                REQUIRE (session.loadPreset (preset.preset, preset.name));
            }
        REQUIRE (found);
        // A noise gate: the Gate's full ratio, at least 60 dB of Range, Hysteresis over the default against chatter.
        CHECK (std::isinf (plainValue (*parameter (processor, ids::ratioId))));
        CHECK (plainValue (*parameter (processor, ids::rangeId)) >= 60.0f);
        CHECK (plainValue (*parameter (processor, ids::hysteresisId)) > 6.0f);
        CHECK (plainValue (*parameter (processor, ids::lookaheadOnId)) < 0.5f); // no latency on a live instrument
    }
}

TEST_CASE ("Each Factory Preset sets the Gate Source its category names")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor processor;
    auto& session = processor.session();
    const auto dash = juce::String::fromUTF8 (" \xe2\x80\x93 ");
    for (const auto& preset : session.presetLibrary().factoryPresets())
    {
        CAPTURE (preset.name);
        REQUIRE (session.loadPreset (preset.preset, preset.name));
        const auto category = preset.name.upToFirstOccurrenceOf (dash, false, false);
        const auto expected = category == "Mix" ? gate1::Source::vocals
                              : category == "Default" ? gate1::Source::drums
                                                      : static_cast<gate1::Source> (gate1::sourceNames().indexOf (category));
        REQUIRE ((gate1::sourceNames().contains (category) || category == "Mix" || category == "Default"));
        CHECK (processor.heldSource() == expected);
    }
}
