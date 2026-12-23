// The Plugin Shell's Sidechain bus, its reported latency and Key Listen, driven as a host drives them.

#include "Parameters.h"
#include "TemporaryProcessor.h"

#include "plugkit/test/OfflineAudition.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <numbers>

namespace
{

constexpr double sampleRate = 48000.0;
constexpr int blockSize = 512;

void set (juce::AudioProcessor& processor, const juce::String& id, float plain)
{
    for (auto* p : processor.getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p); ranged != nullptr && ranged->getParameterID() == id)
            ranged->setValueNotifyingHost (ranged->convertTo0to1 (plain));
}

juce::AudioProcessor::BusesLayout layoutOf (const juce::AudioChannelSet& main, const juce::AudioChannelSet& sidechain)
{
    juce::AudioProcessor::BusesLayout layout;
    layout.inputBuses.add (main);
    layout.inputBuses.add (sidechain);
    layout.outputBuses.add (main);
    return layout;
}

// Plays one silent block, as the host's audio thread does.
void playBlock (juce::AudioProcessor& processor)
{
    juce::AudioBuffer<float> buffer (std::max (processor.getTotalNumInputChannels(), processor.getTotalNumOutputChannels()), blockSize);
    buffer.clear();
    juce::MidiBuffer midi;
    processor.processBlock (buffer, midi);
}

// Plays a second of a quiet 1 kHz sine on the main bus, with a 100 Hz sine of sidechainAmplitude on the Sidechain
// (when it has channels), and returns the main bus's last sample over the input's.
float lastGain (gate1::PluginProcessor& processor, double sidechainAmplitude)
{
    const int mainChannels = processor.getMainBusNumInputChannels();
    const int sidechainChannels = processor.getChannelCountOfBus (true, 1);
    juce::AudioBuffer<float> buffer (std::max (processor.getTotalNumInputChannels(), processor.getTotalNumOutputChannels()), blockSize);
    juce::MidiBuffer midi;
    float in = 0.0f, out = 0.0f;
    constexpr int blocks = static_cast<int> (sampleRate) / blockSize;
    for (int block = 0, n = 0; block < blocks; ++block)
    {
        buffer.clear();
        for (int i = 0; i < blockSize; ++i, ++n)
        {
            in = static_cast<float> (0.001 * std::sin (2.0 * std::numbers::pi * 1000.0 * n / sampleRate + 1.0));
            for (int ch = 0; ch < mainChannels; ++ch)
                buffer.setSample (ch, i, in);
            for (int ch = 0; ch < sidechainChannels; ++ch)
                buffer.setSample (mainChannels + ch, i, static_cast<float> (sidechainAmplitude * std::sin (2.0 * std::numbers::pi * 100.0 * n / sampleRate)));
        }
        // Keep the meter tap for the final settled block even on a short history ring.
        if (block == blocks - 1) processor.skipLevels();
        processor.processBlock (buffer, midi);
        out = buffer.getSample (0, blockSize - 1);
    }
    return out / in;
}

} // namespace

TEST_CASE ("Mono and stereo tracks take a stereo, mono or no Sidechain")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor processor;
    const auto mono = juce::AudioChannelSet::mono(), stereo = juce::AudioChannelSet::stereo(), none = juce::AudioChannelSet::disabled();
    for (const auto& main : { mono, stereo })
        for (const auto& sidechain : { mono, stereo, none })
        {
            CAPTURE (main.getDescription(), sidechain.getDescription());
            CHECK (processor.checkBusesLayoutSupported (layoutOf (main, sidechain)));
        }
    juce::AudioProcessor::BusesLayout monoToStereo;
    monoToStereo.inputBuses.add (mono);
    monoToStereo.inputBuses.add (none);
    monoToStereo.outputBuses.add (stereo);
    CHECK_FALSE (processor.checkBusesLayoutSupported (monoToStereo));
    CHECK_FALSE (processor.checkBusesLayoutSupported (layoutOf (stereo, juce::AudioChannelSet::create5point1())));
}

TEST_CASE ("The Sidechain keys the Gate on every track and Sidechain layout")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const auto main = GENERATE (juce::AudioChannelSet::mono(), juce::AudioChannelSet::stereo());
    const auto sidechain = GENERATE (juce::AudioChannelSet::mono(), juce::AudioChannelSet::stereo());
    CAPTURE (main.getDescription(), sidechain.getDescription());
    host::TemporaryProcessor processor;
    REQUIRE (processor.setBusesLayout (layoutOf (main, sidechain)));
    set (processor, gate1::parameters::detectionSourceId, 1.0f);
    processor.prepareToPlay (sampleRate, blockSize);
    // A loud key holds the Gate open on the quiet track; a quiet one lets it close by Gate Range (40 dB).
    CHECK_THAT (lastGain (processor, 0.5), Catch::Matchers::WithinRel (1.0f, 1.0e-4f));
    CHECK_THAT (lastGain (processor, 0.00001), Catch::Matchers::WithinRel (0.01f, 1.0e-2f));
}

TEST_CASE ("With the Sidechain disabled, External holds the Gate open")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor processor;
    REQUIRE (processor.setBusesLayout (layoutOf (juce::AudioChannelSet::stereo(), juce::AudioChannelSet::disabled())));
    set (processor, gate1::parameters::detectionSourceId, 1.0f);
    processor.prepareToPlay (sampleRate, blockSize);
    CHECK (lastGain (processor, 0.0) == 1.0f);
    processor.setKeyListen (true);
    CHECK (lastGain (processor, 0.0) == 1.0f);
    CHECK_FALSE (processor.keyListen());
}

TEST_CASE ("External key routing distinguishes silence from a missing bus in both Gate and Duck on audio and GR")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const auto stereo = juce::AudioChannelSet::stereo();
    const bool duck = GENERATE (false, true);
    CAPTURE (duck);
    host::TemporaryProcessor processor;
    set (processor, gate1::parameters::gateModeId, duck ? 1.0f : 0.0f);
    set (processor, gate1::parameters::detectionSourceId, 1.0f);
    auto connect = [&] (bool connected) {
        REQUIRE (processor.setBusesLayout (layoutOf (stereo, connected ? stereo : juce::AudioChannelSet::disabled())));
        processor.prepareToPlay (sampleRate, blockSize);
    };
    auto checkGain = [&] (double send, bool attenuated) {
        CAPTURE (send, attenuated);
        CHECK_THAT (lastGain (processor, send), Catch::Matchers::WithinRel (attenuated ? 0.01f : 1.0f, 0.01f));
        gate1::LevelRecord record;
        REQUIRE (processor.readLevels (&record, 1) == 1);
        CHECK_THAT (record.gainReductionDb, Catch::Matchers::WithinAbs (attenuated ? 40.0 : 0.0, 0.1));
    };
    connect (true);
    checkGain (0.5, duck);
    checkGain (0.0, ! duck);
    processor.releaseResources();
    connect (false);
    checkGain (0.0, false);
    processor.releaseResources();
    connect (true);
    checkGain (0.5, duck);
}

TEST_CASE ("The reported latency follows the Gate Lookahead switch, from the host and from a restored session")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor processor;
    processor.prepareToPlay (sampleRate, blockSize);
    CHECK (processor.getLatencySamples() == 0);
    set (processor, gate1::parameters::lookaheadOnId, 1.0f);
    playBlock (processor);
    processor.reportLatency();
    CHECK (processor.getLatencySamples() == 480);
    juce::MemoryBlock withLookahead;
    processor.getStateInformation (withLookahead);
    set (processor, gate1::parameters::lookaheadOnId, 0.0f);
    playBlock (processor);
    processor.reportLatency();
    CHECK (processor.getLatencySamples() == 0);

    host::TemporaryProcessor restored;
    restored.prepareToPlay (96000.0, blockSize);
    restored.setStateInformation (withLookahead.getData(), static_cast<int> (withLookahead.getSize()));
    CHECK (restored.getLatencySamples() == 960);
}

TEST_CASE ("Gate Lookahead automated on the audio thread tells the host its latency from the message thread")
{
    // A host automates on its audio thread, where telling it a new latency would take its locks: the block posts the
    // latency, and the host has it once the message thread reports it, as the timer does.
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor processor;
    processor.prepareToPlay (sampleRate, blockSize);
    set (processor, gate1::parameters::lookaheadOnId, 1.0f);
    CHECK (processor.getLatencySamples() == 0);
    playBlock (processor);
    CHECK (processor.getLatencySamples() == 0);
    processor.reportLatency();
    CHECK (processor.getLatencySamples() == 480);
}

TEST_CASE ("Key Listen is the editor's alone: no host parameter, and no saved session starts with it on")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor processor;
    processor.setKeyListen (true);
    CHECK (processor.heldSettings().keyListen);
    juce::MemoryBlock state;
    processor.getStateInformation (state);
    host::TemporaryProcessor restored;
    restored.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
    CHECK_FALSE (restored.keyListen());
    processor.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
    CHECK_FALSE (processor.keyListen());
    for (auto* parameter : processor.getParameters())
        CHECK_FALSE (parameter->getName (100).containsIgnoreCase ("Listen"));
}

TEST_CASE ("Offline audio excludes a held detector audition from the first sample and resumes it live")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor processor;
    const auto stereo = juce::AudioChannelSet::stereo();
    REQUIRE (processor.setBusesLayout (layoutOf (stereo, stereo)));
    processor.parameterState().getParameter (gate1::parameters::detectionSourceId)->setValueNotifyingHost (1.0f);
    processor.setKeyListen (true);
    plugkit::test::checkOfflineAudition (processor);
}
