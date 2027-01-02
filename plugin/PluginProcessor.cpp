#include "PluginProcessor.h"

#include "FactoryPresets.h"
#include "PluginEditor.h"

#include "plugkit/GateSource.h"
#include "plugkit/NoSubnormals.h"

#include <cmath>
#include <utility>

namespace gate1
{

namespace
{

const juce::Identifier versionProperty { "version" };
// Before version 3, timing was a source-specific curve plus three logarithmic trims.
// Convert each snapshot independently so switching A/B or comparing a preset stays accurate.
void migrateTiming (juce::ValueTree snapshot)
{
    namespace legacy = plugkit::gateSource;
    const auto take = [&snapshot] (const char* id, double fallback = 0.0) {
        const auto entry = snapshot.getChildWithProperty ("id", id);
        if (! entry.isValid()) return fallback;
        const double value = entry.getProperty ("value", fallback);
        snapshot.removeChild (entry, nullptr);
        return std::isfinite (value) ? value : fallback;
    };
    const auto index = std::lround (std::clamp (take ("gate_source"), 0.0, static_cast<double> (legacy::sourceCount - 1)));
    const auto timing = legacy::timingAt (static_cast<legacy::Source> (index), take ("gate_character", 0.5));
    const auto convert = [&] (const char* id, const char* oldId, double baseMs, ParameterRange range) {
        const double factor = std::pow (4.0, std::clamp (take (oldId), -1.0, 1.0));
        if (! snapshot.getChildWithProperty ("id", id).isValid())
            snapshot.appendChild (juce::ValueTree ("PARAM", { { "id", id }, { "value", std::clamp (baseMs * factor, range.low, range.high) } }), nullptr);
    };
    convert (parameters::attackId, "gate_attack_trim", timing.attackMs, parameterRanges::attack);
    convert (parameters::holdId, "gate_hold_trim", timing.holdMs, parameterRanges::hold);
    convert (parameters::releaseId, "gate_release_trim", timing.releaseMs, parameterRanges::release);
}

// Brings a saved state, or a Preset, from an older version up to stateVersion, one version at a time.
void migrate (juce::ValueTree& state)
{
    const int version = state.getProperty (versionProperty, 0);
    if (version < 1)
        state.setProperty (versionProperty, 1, nullptr);
    // 1 to 2: A/B Compare. The settings are side A's, B is a copy of them, and neither has a Loaded Preset.
    if (version < 2)
    {
        state.appendChild (plugkit::ui::ABCompare::initialState(), nullptr);
        state.setProperty (versionProperty, 2, nullptr);
    }
    if (version < 3)
    {
        migrateTiming (state);
        for (const auto& child : state.getChildWithName (plugkit::ui::ABCompare::stateType))
            if (child.hasType ("Side") || child.hasType ("LoadedPreset"))
                migrateTiming (child);
        state.setProperty (versionProperty, 3, nullptr);
    }
}

plugkit::ui::Session::Config sessionConfig (juce::File userSettingsFile, juce::File presetFolder)
{
    plugkit::ui::Session::Config config;
    config.productName = "gate1";
    // The root type is the saved state's, gate1. The extension and the type are permanent once released: a Preset
    // file keeps both.
    config.presetFileExtension = ".gate1preset";
    // The Factory Presets the plugin bundles (presets/factory), each named by its file's name without the extension.
    config.factoryPresets = plugkit::ui::PresetLibrary::bundledFactoryPresets (
        { FactoryPresets::namedResourceListSize, FactoryPresets::namedResourceList, FactoryPresets::originalFilenames, FactoryPresets::getNamedResource },
        config.presetFileExtension);
    config.stateVersion = PluginProcessor::stateVersion;
    config.migrate = migrate;
    config.window = PluginProcessor::window;
    config.userSettingsFile = std::move (userSettingsFile);
    config.presetFolder = std::move (presetFolder);
    return config;
}

} // namespace

PluginProcessor::PluginProcessor() : PluginProcessor (plugkit::ui::UserSettings::defaultFile ("gate1"), {}) {}

PluginProcessor::PluginProcessor (juce::File userSettingsFile, juce::File presetFolder)
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withInput ("Sidechain", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      parameters (*this, nullptr, "gate1", parameters::createLayout()),
      sessionState (*this, parameters, sessionConfig (std::move (userSettingsFile), std::move (presetFolder)))
{
    observation.thresholdIndex = parameters.getParameter (parameters::thresholdId)->getParameterIndex();
    addListener (&observation);
}

PluginProcessor::~PluginProcessor(){ removeListener(&observation); }

void PluginProcessor::prepareToPlay (double sampleRate, int maximumExpectedSamplesPerBlock)
{
    observation.invalidate();
    engine.prepare (sampleRate, maximumExpectedSamplesPerBlock, getMainBusNumOutputChannels());
    publishedSincePrepare = false;
    preparedSampleRate = sampleRate;
    latency.reportNow (gate1::latencySamples (reader.read().lookaheadOn, sampleRate));
}

bool PluginProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    // Mono and stereo tracks, the same in and out, with a stereo, mono or no Sidechain.
    const auto& main = layouts.getMainOutputChannelSet();
    const auto sidechain = layouts.getChannelSet (true, 1);
    return layouts.getMainInputChannelSet() == main
           && (main == juce::AudioChannelSet::mono() || main == juce::AudioChannelSet::stereo())
           && (sidechain.isDisabled() || sidechain == juce::AudioChannelSet::mono() || sidechain == juce::AudioChannelSet::stereo());
}

void PluginProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    play (buffer, false);
}

void PluginProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    play (buffer, true);
}

void PluginProcessor::play (juce::AudioBuffer<float>& buffer, bool hostBypassed)
{
    const plugkit::NoSubnormals noSubnormals;
    // Host Automation arrives on the audio thread, so the Settings are read here, once per block, and handed over
    // only when they differ from the last. Key Listen, held by the editor, rides along, and so does the host's bypass,
    // as Global Bypass.
    auto settings = heldSettings();
    settings.globalBypass = settings.globalBypass || hostBypassed;
    // Release on the audio block that loses the key, even before the editor refreshes.
    if (settings.keyListen && (settings.globalBypass
        || (settings.detectionSource == plugkit::dynamics::DetectionSource::External && getChannelCountOfBus (true, 1) == 0)))
    {
        setKeyListen (false);
        settings.keyListen = false;
    }
    // Suppress the audition and any fade still in flight from live playback.
    if (isNonRealtime())
    {
        settings.keyListen = false;
        engine.clearAuditionFade();
    }
    if (! publishedSincePrepare || settings != publishedSettings)
    {
        publishedSettings = settings;
        publishedSincePrepare = true;
        engine.setSettings (settings);
        // A Gate Lookahead switch that moved reaches the host from the message thread, a timer tick later.
        latency.post (engine.latencySamples());
    }

    auto main = getBusBuffer (buffer, false, 0);
    const auto sidechainBuffer = getBusBuffer (buffer, true, 1);
    const ConstAudioBlock sidechain { sidechainBuffer.getArrayOfReadPointers(), sidechainBuffer.getNumChannels(), sidechainBuffer.getNumSamples() };
    observation.push(main.getReadPointer(0),main.getNumSamples(),preparedSampleRate==48000 && main.getNumChannels()==1 && !isNonRealtime() && Observation::supported(settings));
    engine.process ({ main.getArrayOfWritePointers(), main.getNumChannels(), main.getNumSamples() },
                    sidechain.numChannels > 0 ? &sidechain : nullptr);
}

juce::AudioProcessorEditor* PluginProcessor::createEditor()
{
    return new PluginEditor (*this);
}

void PluginProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = sessionState.saved();
    if (const auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void PluginProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    observation.invalidate();
    const auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (parameters.state.getType()))
        return;
    // Discard the retired view flag from older projects. Audio settings are unchanged.
    sessionState.restore (juce::ValueTree::fromXml (*xml), [] (juce::ValueTree& state) {
        state.removeProperty ("advanced", nullptr);
    });
    // Audition and clip lights belong to the previous playback.
    setKeyListen (false);
    clearClipLights();
    // The host hears a restored Gate Lookahead switch's latency at once, if a sample rate is prepared; the next block
    // played posts the same.
    if (const double sampleRate = preparedSampleRate; sampleRate > 0.0)
        latency.reportNow (gate1::latencySamples (reader.read().lookaheadOn, sampleRate));
}

} // namespace gate1

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new gate1::PluginProcessor();
}
