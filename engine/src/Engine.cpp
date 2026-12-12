#include "gate1/Engine.h"

#include "plugkit/Crossfade.h"
#include "plugkit/Glide.h"
#include "plugkit/NonFinite.h"
#include "plugkit/RunGrid.h"
#include "plugkit/Units.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>

namespace gate1
{

namespace
{
// The most channels a block holds: the main bus and the Sidechain are each mono or stereo.
constexpr int maxChannels = 2;
} // namespace

void Engine::prepare (double sampleRate, int, int numChannels)
{
    numChannels = std::clamp (numChannels, 1, maxChannels);
    gate.prepare (sampleRate, numChannels, plugkit::dynamics::GateSettings {}.levelHoldMs, lookaheadBudgetMs);
    key.prepare (sampleRate, numChannels, plugkit::runSamples);
    keyDelay.prepare (numChannels, gate1::latencySamples (true, sampleRate));
    heard.assign (static_cast<std::size_t> (numChannels), std::vector<float> (static_cast<std::size_t> (plugkit::runSamples)));
    heardPointers.assign (static_cast<std::size_t> (numChannels), nullptr);
    for (std::size_t ch = 0; ch < heard.size(); ++ch)
        heardPointers[ch] = heard[ch].data();
    // Glides of plugkit's time constant, each settled once within a millionth.
    listenShare.configure (plugkit::glideTimeConstantSeconds * sampleRate, 1.0e-6);
    gain.configure (plugkit::glideTimeConstantSeconds * sampleRate, 1.0e-6);
    runPosition = 0;
    inputPeak = outputPeak = 0.0f;
    smallestGain = 1.0;
    levels.prepare (sampleRate);
    for (auto& tap : outputLevels)
        tap.prepare (sampleRate);
    apply (true);
}

void Engine::setSettings (const Settings& settings)
{
    current = settings;
    apply (false);
}

plugkit::dynamics::GateSettings Engine::gateSettings() const
{
    // Global Bypass switches the Gate off, which fades its Gain Reduction out and leaves the audio as it is, delayed
    // still while Gate Lookahead is on, so the reported latency holds.
    return { .on = ! current.globalBypass,
             .mode = current.gateMode,
             .thresholdDb = current.thresholdDb,
             .rangeDb = current.rangeDb,
             .inverseRatio = std::isinf (current.ratio) ? 0.0 : 1.0 / current.ratio,
             .kneeDb = current.kneeDb,
             .attackMs = current.attackMs,
             .releaseMs = current.releaseMs,
             .holdMs = current.holdMs,
             .hysteresisDb = current.hysteresisDb,
             .lookaheadOn = current.lookaheadOn,
             .lookaheadMs = current.lookaheadMs };
}

plugkit::dynamics::DetectionEq Engine::keyFilters() const
{
    plugkit::dynamics::DetectionEq eq;
    eq.highPass.on = current.keyHighPassOn;
    eq.highPass.filter.frequency = current.keyHighPassHz;
    eq.lowPass.on = current.keyLowPassOn;
    eq.lowPass.filter.frequency = current.keyLowPassHz;
    eq.highPass.filter.slope = current.keyFilterSlope;
    eq.lowPass.filter.slope = current.keyFilterSlope;
    return eq;
}

void Engine::apply (bool snap)
{
    const auto eq = keyFilters();
    gate.setSettings (gateSettings(), current.detectionSource, eq, snap);
    key.setSource (current.detectionSource);
    key.setDetectionEq (eq, snap);
    plugkit::dynamics::glideTo (listenShare, current.keyListen && ! current.globalBypass ? 1.0 : 0.0, snap);
    plugkit::dynamics::glideTo (gain, targetGain(), snap);
}

plugkit::OutputLevel Engine::readOutputLevel (int channel)
{
    return channel >= 0 && channel < static_cast<int> (outputLevels.size()) ? outputLevels[static_cast<std::size_t> (channel)].read()
                                                                             : plugkit::OutputLevel {};
}

namespace
{
float peakOf (const float* samples, int count)
{
    float peak = 0.0f;
    for (int i = 0; i < count; ++i)
        if (std::isfinite (samples[i]))
            peak = std::max (peak, std::abs (samples[i]));
    return peak;
}

double levelDb (float peak) { return std::max (plugkit::gainToDecibels (static_cast<double> (peak)), plugkit::levelFloorDb); }
} // namespace

double Engine::targetGain() const { return current.globalBypass ? 1.0 : plugkit::decibelsToGain (current.outputGainDb); }

void Engine::process (AudioBlock main, const ConstAudioBlock* sidechain)
{
    assert (main.numChannels <= static_cast<int> (heard.size()));
    assert (sidechain == nullptr || (sidechain->numChannels <= maxChannels && sidechain->numSamples == main.numSamples));
    std::array<float*, maxChannels> mainPointers {};
    std::array<const float*, maxChannels> sidechainPointers {};
    // A NaN or infinite sample on the track plays as silence, before anything reads it: the Gate would pass it on, and
    // the output meter and the host after it would show it. The detection stages silence the key's themselves.
    plugkit::silenceNonFinite (main);
    for (int done = 0; done < main.numSamples;)
    {
        const int piece = std::min (main.numSamples - done, plugkit::runSamples - runPosition);
        for (int ch = 0; ch < main.numChannels; ++ch)
            mainPointers[static_cast<std::size_t> (ch)] = main.channels[ch] + done;
        ConstAudioBlock sidechainPiece {};
        if (sidechain != nullptr)
        {
            for (int ch = 0; ch < sidechain->numChannels; ++ch)
                sidechainPointers[static_cast<std::size_t> (ch)] = sidechain->channels[ch] + done;
            sidechainPiece = { sidechainPointers.data(), sidechain->numChannels, piece };
        }
        processPiece ({ mainPointers.data(), main.numChannels, piece }, sidechain != nullptr ? &sidechainPiece : nullptr);
        done += piece;
        runPosition = (runPosition + piece) % plugkit::runSamples;
    }
}

void Engine::processPiece (AudioBlock main, const ConstAudioBlock* sidechain)
{
    if (runPosition == 0)
        gate.startRun();
    for (int ch = 0; ch < main.numChannels; ++ch)
        inputPeak = std::max (inputPeak, peakOf (main.channels[ch], main.numSamples));

    // The key, as the Gate hears it, from the input before the Gate changes it: each main channel plays the detection
    // channel it follows, a mono key on both, and a stereo key on a mono track as the average of its two.
    const auto keySignal = key.process ({ main.channels, main.numChannels, main.numSamples }, sidechain);
    for (int ch = 0; ch < main.numChannels; ++ch)
        for (int i = 0; i < main.numSamples; ++i)
            heardPointers[static_cast<std::size_t> (ch)][i] =
                keySignal.numChannels == 1   ? keySignal.channels[0][i]
                : main.numChannels == 1      ? 0.5f * (keySignal.channels[0][i] + keySignal.channels[1][i])
                                             : keySignal.channels[ch][i];
    const AudioBlock heardPiece { heardPointers.data(), main.numChannels, main.numSamples };
    keyDelay.process ({ heardPiece.channels, heardPiece.numChannels, heardPiece.numSamples }, heardPiece, gate.latencySamples());

    gate.process (main, sidechain, [this] (double g) { smallestGain = std::min (smallestGain, g); });

    // Key Listen fades the output to the key and back; let go and settled, the audio plays bit for bit.
    plugkit::crossfade (listenShare, main, { heardPiece.channels, heardPiece.numChannels, heardPiece.numSamples });

    for (int i = 0; i < main.numSamples; ++i)
    {
        const auto g = static_cast<float> (gain.next());
        for (int ch = 0; ch < main.numChannels; ++ch)
            main.channels[ch][i] *= g;
    }

    for (int ch = 0; ch < main.numChannels; ++ch)
    {
        outputPeak = std::max (outputPeak, peakOf (main.channels[ch], main.numSamples));
        outputLevels[static_cast<std::size_t> (ch)].process (main.channels[ch], main.numSamples);
    }
    if (runPosition + main.numSamples == plugkit::runSamples)
    {
        levels.push ({ .inputDb = levelDb (inputPeak),
                       .outputDb = levelDb (outputPeak),
                       .gainReductionDb = smallestGain < 1.0 ? -plugkit::gainToDecibels (smallestGain) : 0.0 });
        inputPeak = outputPeak = 0.0f;
        smallestGain = 1.0;
    }
}

} // namespace gate1
