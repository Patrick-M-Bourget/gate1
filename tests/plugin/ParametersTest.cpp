// Every host parameter as a host drives it: each one reaches the Gate's Settings, and every parameter at either end of
// its range, all at once, still plays finite audio on a mono or stereo track.

#include "Parameters.h"
#include "TemporaryProcessor.h"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <numbers>

namespace
{

juce::AudioProcessor::BusesLayout layoutOf (const juce::AudioChannelSet& main)
{
    juce::AudioProcessor::BusesLayout layout;
    layout.inputBuses.add (main);
    layout.inputBuses.add (juce::AudioChannelSet::stereo());
    layout.outputBuses.add (main);
    return layout;
}

} // namespace

TEST_CASE ("Every host parameter moves the Gate: none is left unread")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor processor;
    for (auto* p : processor.getParameters())
    {
        auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p);
        REQUIRE (ranged != nullptr);
        CAPTURE (ranged->getParameterID());
        const float start = ranged->getValue();
        const auto before = processor.heldSettings();
        // To whichever end of its range is further from where it sits.
        ranged->setValueNotifyingHost (start < 0.5f ? 1.0f : 0.0f);
        CHECK (processor.heldSettings() != before);
        ranged->setValueNotifyingHost (start);
        CHECK (processor.heldSettings() == before);
    }
}

TEST_CASE ("Every parameter at either end of its range, all at once, plays finite audio on a mono or stereo track")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    for (const auto& main : { juce::AudioChannelSet::mono(), juce::AudioChannelSet::stereo() })
        for (const float end : { 0.0f, 1.0f })
        {
            CAPTURE (main.size(), end);
            host::TemporaryProcessor processor;
            REQUIRE (processor.setBusesLayout (layoutOf (main)));
            for (auto* p : processor.getParameters())
                if (dynamic_cast<juce::RangedAudioParameter*> (p)->getParameterID() != gate1::parameters::globalBypassId)
                    p->setValueNotifyingHost (end);
            processor.prepareToPlay (48000.0, 256);
            juce::AudioBuffer<float> buffer (processor.getTotalNumInputChannels(), 256);
            juce::MidiBuffer midi;
            int n = 0;
            for (int block = 0; block < 200; ++block)
            {
                for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
                    for (int i = 0; i < 256; ++i)
                        buffer.setSample (ch, i, static_cast<float> (0.5 * std::sin (2.0 * std::numbers::pi * 300.0 * (n + i) / 48000.0 + ch)));
                n += 256;
                processor.processBlock (buffer, midi);
                for (int ch = 0; ch < main.size(); ++ch)
                    for (int i = 0; i < 256; ++i)
                        REQUIRE (std::isfinite (buffer.getSample (ch, i)));
            }
            processor.releaseResources();
        }
}
