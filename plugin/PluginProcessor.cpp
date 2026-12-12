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
// Whether the editor's advanced row is open, saved with the session (the view's, so in no Preset or A/B side).
const juce::Identifier advancedProperty { "advanced" };
const juce::String advancedOpen { "open" }, advancedClosed { "closed" };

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

// The Factory Presets the plugin bundles (presets/factory), each named by its file's name without the extension.
std::vector<plugkit::ui::PresetLibrary::FactoryPresetData> factoryPresets (const juce::String& fileExtension)
{
    std::vector<plugkit::ui::PresetLibrary::FactoryPresetData> presets;
    for (int i = 0; i < FactoryPresets::namedResourceListSize; ++i)
    {
        int size = 0;
        const auto* data = FactoryPresets::getNamedResource (FactoryPresets::namedResourceList[i], size);
        presets.push_back ({ juce::String::fromUTF8 (FactoryPresets::originalFilenames[i]).upToLastOccurrenceOf (fileExtension, false, false),
                             data,
                             size });
    }
    return presets;
}

plugkit::ui::Session::Config sessionConfig (juce::File userSettingsFile, juce::File presetFolder)
{
    plugkit::ui::Session::Config config;
    config.productName = "gate1";
    // The root type is the saved state's, gate1. The extension and the type are permanent once released: a Preset
    // file keeps both.
    config.presetFileExtension = ".gate1preset";
    config.factoryPresets = factoryPresets (config.presetFileExtension);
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
    parameters.addParameterListener (parameters::lookaheadOnId, &lookaheadListener);
}

PluginProcessor::~PluginProcessor()
{
    parameters.removeParameterListener (parameters::lookaheadOnId, &lookaheadListener);
}

void PluginProcessor::prepareToPlay (double sampleRate, int maximumExpectedSamplesPerBlock)
{
    engine.prepare (sampleRate, maximumExpectedSamplesPerBlock, getMainBusNumOutputChannels());
    publishedSincePrepare = false;
    preparedSampleRate = sampleRate;
    reportLatency();
}

void PluginProcessor::reportLatency()
{
    // Before the first prepareToPlay() there is no sample rate to report a latency at; prepareToPlay() reports it.
    if (const double sampleRate = preparedSampleRate; sampleRate > 0.0)
        setLatencySamples (gate1::latencySamples (reader.read().lookaheadOn, sampleRate));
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
    if (! publishedSincePrepare || settings != publishedSettings)
    {
        publishedSettings = settings;
        publishedSincePrepare = true;
        engine.setSettings (settings);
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
    state.setProperty (advancedProperty, expandedView() ? advancedOpen : advancedClosed, nullptr);
    if (const auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void PluginProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    const auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (parameters.state.getType()))
        return;
    // A session saved before the advanced row was saved, or by a host that dropped it, opens closed.
    sessionState.restore (juce::ValueTree::fromXml (*xml), [this] (juce::ValueTree& state) {
        setExpandedView (state.getProperty (advancedProperty).toString() == advancedOpen);
        state.removeProperty (advancedProperty, nullptr);
    });
    // The Clip Lights belong to the playing, not the session: a restored one starts with them out.
    clearClipLights();
    // A restore that moved Gate Lookahead On has told the listener; one that didn't changes nothing.
    reportLatency();
}

// ---- Gate Source and Character ----

void PluginProcessor::chooseSource (Source source)
{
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
