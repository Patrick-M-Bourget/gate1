#pragma once

// gate1's DSP Engine: plain C++, with no JUCE (tests/engine/NoJuce.cmake checks it). It starts as Output Gain alone,
// gliding to each new level (plugkit's Smoother), and Global Bypass. The Plugin Shell (plugin/) owns one, and feeds
// it its Settings and its audio on the audio thread.

#include "gate1/Settings.h"

#include "plugkit/Smoother.h"

namespace gate1
{

class Engine
{
public:
    // Before the first block, and whenever the sample rate or the most samples a block holds changes. Allocates
    // nothing that process() needs to allocate later. The gain jumps to the current settings' level.
    void prepare (double sampleRate, int maximumBlockSize, int numChannels);

    // The settings for the next block onward. Audio thread; allocates nothing.
    void setSettings (const Settings& settings);
    const Settings& settings() const { return current; }

    // Plays numSamples of numChannels channels in place. Audio thread; allocates nothing.
    void process (float* const* channels, int numChannels, int numSamples);

private:
    // The gain the current settings ask for: Output Gain's, or unity under Global Bypass.
    double targetGain() const;

    Settings current;
    plugkit::Smoother gain;
};

} // namespace gate1
