#include "PluginProcessor.h"

#include "FactoryPresets.h"
#include "PluginEditor.h"

#include "plugkit/NoSubnormals.h"
#include "plugkit/ui/SetTogether.h"

#include <utility>
#include <vector>

namespace gate1
{

namespace
{

const juce::Identifier versionProperty { "version" };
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
}

PluginProcessor::~PluginProcessor() = default;

void PluginProcessor::prepareToPlay (double sampleRate, int maximumExpectedSamplesPerBlock)
{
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

// ---- Gate Source and Character ----

void PluginProcessor::chooseSource (Source source)
{
    // A setup describes the starting response. Re-selecting it must leave
    // the user's edits alone, including picks from linked Gallery studies.
    if (source == heldSource()) return;
    const auto& s = settingsOf (source);
    const std::vector<std::pair<const char*, double>> writes {
        { parameters::sourceId, static_cast<double> (source) },
        { parameters::characterId, defaultCharacter },
        { parameters::attackTrimId, 0.0 },
        { parameters::holdTrimId, 0.0 },
        { parameters::releaseTrimId, 0.0 },
        { parameters::ratioId, s.ratio },
        { parameters::kneeId, s.kneeDb },
        { parameters::hysteresisId, s.hysteresisDb },
        { parameters::keyHighPassOnId, s.keyHighPassOn ? 1.0 : 0.0 },
        { parameters::keyHighPassId, s.keyHighPassHz },
        { parameters::keyLowPassOnId, s.keyLowPassOn ? 1.0 : 0.0 },
        { parameters::keyLowPassId, s.keyLowPassHz },
        // Each Source's key filters are tuned at the gentlest Key Filter Slope, 12 dB/oct.
        { parameters::keyFilterSlopeId, 0.0 },
        { parameters::lookaheadOnId, 0.0 },
    };
    std::vector<plugkit::ui::NewValue> values;
    for (const auto& [id, plain] : writes)
    {
        auto* parameter = parameters.getParameter (id);
        values.push_back ({ parameter, parameter->convertTo0to1 (static_cast<float> (plain)) });
    }
    // One transaction around the gestures, so the pick is one undo step however the host orders them.
    sessionState.editHistory().beginTransaction();
    plugkit::ui::setTogether (values);
    sessionState.editHistory().endTransaction();
}

Source PluginProcessor::heldSource() const
{
    const int index = juce::roundToInt (parameters.getRawParameterValue (parameters::sourceId)->load());
    return static_cast<Source> (juce::jlimit (0, sourceCount - 1, index));
}

double PluginProcessor::heldCharacter() const { return static_cast<double> (parameters.getRawParameterValue (parameters::characterId)->load()); }

Timing PluginProcessor::heldUntrimmedTiming() const { return reader.untrimmed(); }

} // namespace gate1

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new gate1::PluginProcessor();
}
