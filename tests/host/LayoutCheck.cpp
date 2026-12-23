// Loads a built gate1 the way a host does, through its format wrapper (VST3 or AU), and checks it plays on a mono and
// a stereo track with a stereo, mono or no Sidechain: each layout must load, play its input with Output Gain applied,
// and, with Detection Source External, let a loud Sidechain hold the Gate open and a silent one close it by Gate Range.
// So the host's Sidechain reaches the Gate on every layout; through AU, Sidechain off is not applicable (see main()).
// Run by plugkit's check harness (validate), which looks for it as gate1_sidechain_routing_check. Adapted from comp1's
// tests/host/SidechainRoutingCheck.cpp (comp1 at 1b33045).
//
//   gate1_sidechain_routing_check <path to gate1.vst3>
//   gate1_sidechain_routing_check AU   (the AU must be installed and registered)

#include <juce_audio_processors/juce_audio_processors.h>

#include <cmath>
#include <iostream>
#include <memory>
#include <numbers>
#include <vector>

namespace
{
constexpr double sampleRate = 48000.0;
constexpr int blockSize = 512;

std::unique_ptr<juce::AudioPluginInstance> load (juce::AudioPluginFormatManager& formats, const juce::String& what)
{
    for (int f = 0; f < formats.getNumFormats(); ++f)
    {
        auto* format = formats.getFormat (f);
        const bool au = what == "AU";
        if (au != (format->getName() == "AudioUnit") || (! au && format->getName() != "VST3"))
            continue;
        juce::StringArray candidates;
        if (au)
            candidates = format->searchPathsForPlugins ({}, false, false);
        else
            candidates.add (what);
        for (const auto& candidate : candidates)
        {
            juce::OwnedArray<juce::PluginDescription> types;
            format->findAllTypesForFile (types, candidate);
            for (auto* type : types)
                if (type->name == "gate1")
                {
                    juce::String error;
                    if (auto instance = formats.createPluginInstance (*type, sampleRate, blockSize, error))
                        return instance;
                    std::cerr << "Couldn't load " << type->fileOrIdentifier << ": " << error << "\n";
                }
        }
    }
    return nullptr;
}

// Sets a host parameter, found by name, to a plain value through the plugin's own text conversion.
bool set (juce::AudioProcessor& plugin, const juce::String& name, const juce::String& text)
{
    for (auto* parameter : plugin.getParameters())
        if (parameter->getName (100) == name)
        {
            parameter->setValueNotifyingHost (parameter->getValueForText (text));
            return true;
        }
    std::cerr << "No parameter " << name << "\n";
    return false;
}

// Level change in dB, on each main channel, of a 1 kHz sine through the plugin (a different phase per channel), with a
// 100 Hz sine of sidechainAmplitude on each Sidechain channel, once the Gate and Output Gain have settled. The worst
// channel's: the one furthest from expectedDb.
double gainDb (juce::AudioProcessor& plugin, double sidechainAmplitude, double expectedDb)
{
    const int channels = plugin.getMainBusNumOutputChannels();
    const int sidechainChannels = plugin.getBusCount (true) > 1 ? plugin.getChannelCountOfBus (true, 1) : 0;
    juce::AudioBuffer<float> buffer (std::max (plugin.getTotalNumInputChannels(), plugin.getTotalNumOutputChannels()), blockSize);
    juce::MidiBuffer midi;
    std::vector<double> input (static_cast<size_t> (channels)), output (static_cast<size_t> (channels));
    for (int block = 0, n = 0; block < 64; ++block)
    {
        buffer.clear();
        for (int i = 0; i < blockSize; ++i, ++n)
        {
            for (int ch = 0; ch < channels; ++ch)
            {
                const auto s = static_cast<float> (0.25 * std::sin (2.0 * std::numbers::pi * 1000.0 * n / sampleRate + ch));
                buffer.setSample (ch, i, s);
                if (block >= 32)
                    input[static_cast<size_t> (ch)] += s * s;
            }
            for (int ch = 0; ch < sidechainChannels; ++ch)
                buffer.setSample (plugin.getChannelIndexInProcessBlockBuffer (true, 1, ch), i,
                                  static_cast<float> (sidechainAmplitude * std::sin (2.0 * std::numbers::pi * 100.0 * n / sampleRate)));
        }
        plugin.processBlock (buffer, midi);
        if (block >= 32)
            for (int ch = 0; ch < channels; ++ch)
                for (int i = 0; i < blockSize; ++i)
                    output[static_cast<size_t> (ch)] += buffer.getSample (ch, i) * buffer.getSample (ch, i);
    }
    double worst = expectedDb;
    for (int ch = 0; ch < channels; ++ch)
    {
        const double db = 10.0 * std::log10 (output[static_cast<size_t> (ch)] / input[static_cast<size_t> (ch)]);
        if (std::abs (db - expectedDb) > std::abs (worst - expectedDb))
            worst = db;
    }
    return worst;
}
} // namespace

int main (int argc, char* argv[])
{
    if (argc != 2)
    {
        std::cerr << "usage: gate1_sidechain_routing_check <gate1.vst3 path | AU>\n";
        return 2;
    }
    const juce::ScopedJuceInitialiser_GUI juce;
    juce::AudioPluginFormatManager formats;
    juce::addHeadlessDefaultFormatsToManager (formats);
    auto plugin = load (formats, argv[1]);
    if (plugin == nullptr)
    {
        std::cerr << "gate1 not found: " << argv[1] << "\n";
        return 1;
    }
    std::cout << "Main and Sidechain layouts through " << plugin->getPluginDescription().pluginFormatName << "\n";
    int failures = 0;
    const auto check = [&failures] (const juce::String& what, double measured, double expectedDb, double toleranceDb) {
        const bool ok = std::abs (measured - expectedDb) <= toleranceDb;
        failures += ok ? 0 : 1;
        std::cout << (ok ? "  ok    " : "  FAIL  ") << what << ": " << juce::String (measured, 3) << " dB (expected "
                  << juce::String (expectedDb, 1) << ")\n";
    };
    for (const auto& channels : { juce::AudioChannelSet::mono(), juce::AudioChannelSet::stereo() })
        for (const auto& sidechain : { juce::AudioChannelSet::disabled(), juce::AudioChannelSet::mono(), juce::AudioChannelSet::stereo() })
        {
            juce::AudioProcessor::BusesLayout layout;
            layout.inputBuses.add (channels);
            layout.inputBuses.add (sidechain);
            layout.outputBuses.add (channels);
            const auto description = channels.getDescription() + ", Sidechain "
                                     + (sidechain.isDisabled() ? juce::String ("off") : sidechain.getDescription());
            if (! plugin->setBusesLayout (layout))
            {
                // An AU has no disabled bus: its input elements are fixed in number and each always has a stream
                // format of one channel or more, so JUCE's AU wrapper enables every bus and refuses a 0-channel
                // format on the Sidechain's element. A host leaves the element unconnected instead, and the wrapper
                // hands the plugin silence on it. So Sidechain off is not applicable through AU, and counts as
                // neither a pass nor a failure. Any other format must take the layout. (comp1's
                // SidechainRoutingCheck.cpp, at f5b4b5b.)
                const bool notApplicable = sidechain.isDisabled() && plugin->getPluginDescription().pluginFormatName == "AudioUnit";
                std::cout << (notApplicable ? "  n/a   " : "  FAIL  ") << description
                          << (notApplicable ? ": AU has no disabled bus\n" : ": layout refused\n");
                failures += notApplicable ? 0 : 1;
                continue;
            }
            plugin->prepareToPlay (sampleRate, blockSize);
            if (! set (*plugin, "Output Gain", "-12") || ! set (*plugin, "Detection Source", "External")
                || ! set (*plugin, "Gate Attack", "0.02") || ! set (*plugin, "Gate Hold", "15") || ! set (*plugin, "Gate Release", "10"))
                return 1;
            // A loud key holds the Gate open; with the Sidechain off, External hears nothing and stays open too.
            check (description + ", key loud", gainDb (*plugin, 0.5, -12.0), -12.0, 0.01);
            // A silent key closes it by Gate Range, 40 dB.
            if (! sidechain.isDisabled())
                check (description + ", key silent", gainDb (*plugin, 0.0, -52.0), -52.0, 0.1);
            plugin->releaseResources();
        }
    std::cout << (failures == 0 ? "SUCCESS\n" : "FAILED\n");
    return failures == 0 ? 0 : 1;
}
