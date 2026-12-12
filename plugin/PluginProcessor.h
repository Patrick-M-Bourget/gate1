#pragma once

#include "Parameters.h"
#include "Sources.h"
#include "gate1/Engine.h"
#include "plugkit/ui/ClipLights.h"
#include "plugkit/ui/LevelHistory.h"
#include "plugkit/ui/OutputLevelSource.h"
#include "plugkit/ui/Session.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <algorithm>
#include <atomic>

namespace gate1
{

// The Plugin Shell: the JUCE processor around the Engine. It turns the host parameters into Settings once a block, and
// saves, restores and edits them through its Session: Presets, A/B Compare and undo and redo. Not final: a test's
// processor derives from it only to keep its per-user settings and User Presets in a folder of its own. The editor's
// meters read the Engine's level taps through it: the Output Meter its Output Level and Clip Lights, and the Level and
// Gain Reduction Graph and the Gain Reduction meter its level history.
class PluginProcessor : public juce::AudioProcessor,
                        public plugkit::ui::OutputLevelSource,
                        public plugkit::ui::LevelHistorySource<LevelRecord>
{
public:
    // As it ships: the per-user settings in UserSettings::defaultFile ("gate1"), and User Presets in
    // Documents/gate1/Presets.
    PluginProcessor();
    // With the per-user settings file and the User Preset folder given, so a test keeps both in a folder of its own.
    PluginProcessor (juce::File userSettingsFile, juce::File presetFolder);
    ~PluginProcessor() override;

    void prepareToPlay (double sampleRate, int maximumExpectedSamplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override;
    using AudioProcessor::processBlock;
    // The host's own bypass: played as processBlock() plays, with Global Bypass forced on, so it glides in and out
    // click-free. The Global Bypass host parameter isn't written.
    void processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override;
    using AudioProcessor::processBlockBypassed;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    // The version of the saved state's format, and of a Preset's. Restoring a session or loading a Preset brings an
    // older one up to it one version at a time. Bump it, and add a step to the migration, whenever the format changes.
    // Version 1 is the parameters' state with its version; version 2 adds A/B Compare.
    static constexpr int stateVersion = 2;
    // The window's logical size (as at 100% UI Scale), and its limits: at the minimum the header's groups fit.
    static constexpr plugkit::ui::Session::Window window { { 1200, 760 }, { 960, 600 }, { 2560, 1600 } };

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // The session state the editor edits through: the undo history, A/B Compare and the Preset Library.
    plugkit::ui::Session& session() { return sessionState; }
    // The host parameters, which the editor's controls attach to.
    juce::AudioProcessorValueTreeState& parameterState() { return parameters; }
    // The Settings the host parameters hold, as the Plugin Shell hands them to the Engine, Key Listen included. Any
    // thread.
    Settings heldSettings() const
    {
        auto settings = reader.read();
        settings.keyListen = keyListen();
        return settings;
    }

    // Key Listen: plays what the Gate hears in place of the output. The editor holds it; it is no host parameter, so
    // it is in no session, Preset or A/B side, and a reloaded session never starts with it on. Any thread.
    void setKeyListen (bool on) { heldKeyListen.store (on, std::memory_order_relaxed); }
    bool keyListen() const { return heldKeyListen.load (std::memory_order_relaxed); }

    // The Output Meter's source (plugkit::ui::OutputLevelSource), on the message thread: the main bus's channels.
    int outputLevelChannels() const override { return std::clamp (getMainBusNumOutputChannels(), 1, plugkit::ui::ClipLights::numChannels); }
    plugkit::OutputLevel readOutputLevel (int channel) override { return clipLights.note (channel, engine.readOutputLevel (channel)); }
    bool isClipLit (int channel) const override { return clipLights.isLit (channel); }
    void clearClipLights() override { clipLights.clear(); }

    // The level history's source (plugkit::ui::LevelHistorySource), on the message thread: a LevelRecord for each
    // 16-sample run played since the last read.
    int readLevels (LevelRecord* destination, int maxRecords) override { return engine.readLevels (destination, maxRecords); }
    void skipLevels() override { engine.skipLevels(); }
    int levelHistoryCapacity() const override { return engine.levelHistoryCapacity(); }

    // Whether the editor shows its expanded view's row (Gate Knee, Hysteresis, Gate Lookahead). Held here so it stays
    // while the editor closes and opens again; it is in no session, Preset or A/B side. Message thread.
    bool expandedView() const { return expanded; }
    void setExpandedView (bool on) { expanded = on; }

    // Picks a Gate Source: writes it and its starting settings (Sources.h), Gate Attack, Gate Hold and Gate Release at
    // the middle of its Character, as one undo step inside gestures. Message thread.
    void chooseSource (Source source);
    // Moves Gate Attack, Gate Hold and Gate Release to character (0 Tight, 1 Natural) on the Gate Source's range,
    // inside gestures the caller opens (beginCharacterEdit, endCharacterEdit), so a drag is one undo step.
    void beginCharacterEdit();
    void setCharacter (double character);
    void endCharacterEdit();
    // The Gate Source the host parameter holds, and where Gate Attack, Gate Hold and Gate Release sit on its Character
    // range: nothing when they are set apart from it ("Custom").
    Source heldSource() const;
    std::optional<double> heldCharacter() const;

    // Global Bypass's raw value, which the Level and Gain Reduction Graph dims its Gain Reduction by.
    const std::atomic<float>& globalBypassValue() const { return *parameters.getRawParameterValue (parameters::globalBypassId); }

private:
    void play (juce::AudioBuffer<float>& buffer, bool hostBypassed);

    juce::AudioProcessorValueTreeState parameters;
    parameters::SettingsReader reader { parameters };
    plugkit::ui::Session sessionState;
    Engine engine;
    // The Settings last handed to the Engine, on the audio thread only.
    Settings publishedSettings;
    bool publishedSincePrepare = false;
    std::atomic<bool> heldKeyListen { false };
    plugkit::ui::ClipLights clipLights;
    bool expanded = false;

    // Reports to the host the latency the Gate Lookahead switch asks for (gate1/Settings.h's latencySamples()), at the
    // sample rate last prepared: at prepareToPlay(), whenever the switch moves (from the editor or the host), and after
    // a state restore. Any thread may call it: setLatencySamples() is safe from any, as JUCE's wrappers pass the change
    // to the host on the message thread.
    void reportLatency();
    std::atomic<double> preparedSampleRate { 0.0 };
    struct LookaheadListener final : juce::AudioProcessorValueTreeState::Listener
    {
        explicit LookaheadListener (PluginProcessor& p) : processor (p) {}
        void parameterChanged (const juce::String&, float) override { processor.reportLatency(); }
        PluginProcessor& processor;
    } lookaheadListener { *this };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PluginProcessor)
};

} // namespace gate1
