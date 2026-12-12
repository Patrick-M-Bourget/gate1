#include "gate1/Engine.h"

#include "plugkit/Units.h"

namespace gate1
{

void Engine::prepare (double sampleRate, int, int)
{
    // A glide of plugkit's time constant, settled once within a millionth of the gain.
    gain.configure (plugkit::glideTimeConstantSeconds * sampleRate, 1.0e-6);
    gain.reset (targetGain());
}

void Engine::setSettings (const Settings& settings)
{
    current = settings;
    gain.setTarget (targetGain());
}

double Engine::targetGain() const { return current.globalBypass ? 1.0 : plugkit::decibelsToGain (current.outputGainDb); }

void Engine::process (float* const* channels, int numChannels, int numSamples)
{
    for (int i = 0; i < numSamples; ++i)
    {
        const auto g = static_cast<float> (gain.next());
        for (int channel = 0; channel < numChannels; ++channel)
            channels[channel][i] *= g;
    }
}

} // namespace gate1
