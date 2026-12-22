// The Factory Presets (presets/factory, the spec's Factory presets, with Guitar – High Gain and Bass – Noise added for
// guitar and bass noise gating): each loads and sets every host parameter it
// names to the value it holds, and every other one to its default, so loading one never leaves a setting behind.
// Each sets the Gate Source its category names (Mix – Duck Under Voice: Vocals, the voice it ducks under), so the
// footer's Source selector reads it.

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

TEST_CASE ("The ten Factory Presets are bundled, named 'Category - Name' with an en dash, but Default")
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
        std::map<juce::String, float> trims;
        for (auto id : { "input_gain", "input_pan", "output_gain", "output_pan", "phase_invert", "pan_mode" })
            trims[id] = plainValue (*parameter (processor, id));
        REQUIRE (session.loadPreset (preset.preset, preset.name));
        CHECK (session.loadedPresetName() == preset.name);
        for (auto* raw : processor.getParameters())
        {
            auto* p = dynamic_cast<juce::RangedAudioParameter*> (raw);
            if (p == nullptr || p->getParameterID() == ids::globalBypassId)
                continue;
            CAPTURE (p->getParameterID());
            const auto found = settings.find (p->getParameterID());
            const auto trim = trims.find (p->getParameterID());
            const float expected = trim != trims.end() ? trim->second
                                  : found != settings.end() ? found->second : plainDefault (*p);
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

TEST_CASE ("Each Factory Preset is a point on its Gate Source's Character, at the timing it was tuned to, with no trims")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor processor;
    auto& session = processor.session();
    const auto dash = juce::String::fromUTF8 (" \xe2\x80\x93 ");
    // The timing each was tuned to (attack, hold, release in ms). A new gate1 (Default) starts at Drums - Snare's.
    const std::map<juce::String, gate1::Timing> tuned {
        { "Default", { 0.05, 40.0, 150.0 } },
        { "Bass" + dash + "Noise", { 1.0, 60.0, 250.0 } },
        { "Drums" + dash + "Kick", { 0.05, 30.0, 80.0 } },
        { "Drums" + dash + "Snare", { 0.05, 40.0, 150.0 } },
        { "Drums" + dash + "Toms", { 0.1, 80.0, 300.0 } },
        { "Guitar" + dash + "High Gain", { 0.1, 10.0, 40.0 } },
        { "Guitar" + dash + "Noise", { 0.5, 40.0, 150.0 } },
        { "Mix" + dash + "Duck Under Voice", { 10.0, 200.0, 500.0 } },
        { "Vocals" + dash + "Expander", { 2.0, 50.0, 250.0 } },
        { "Vocals" + dash + "Spoken Voice", { 2.0, 80.0, 300.0 } },
    };
    int checked = 0;
    for (const auto& preset : session.presetLibrary().factoryPresets())
    {
        CAPTURE (preset.name);
        REQUIRE (tuned.count (preset.name) == 1);
        // From somewhere else on the knob, with trims on, so the load has to move them.
        for (const auto& [id, plain] : { std::pair { ids::characterId, 0.95f }, std::pair { ids::releaseTrimId, 0.5f } })
        {
            auto* p = parameter (processor, id);
            p->setValueNotifyingHost (p->convertTo0to1 (plain));
        }
        REQUIRE (session.loadPreset (preset.preset, preset.name));
        const auto& want = tuned.at (preset.name);
        const auto settings = processor.heldSettings();
        CHECK_THAT (settings.attackMs, WithinRel (want.attackMs, 1.0e-5));
        CHECK_THAT (settings.holdMs, WithinRel (want.holdMs, 1.0e-5));
        CHECK_THAT (settings.releaseMs, WithinRel (want.releaseMs, 1.0e-5));
        for (const auto* id : { ids::attackTrimId, ids::holdTrimId, ids::releaseTrimId })
            CHECK (juce::exactlyEqual (plainValue (*parameter (processor, id)), 0.0f));
        ++checked;
    }
    CHECK (checked == 10);
}
