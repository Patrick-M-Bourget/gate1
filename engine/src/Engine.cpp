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
    gate.prepare (sampleRate, numChannels, plugkit::dynamics::maxStyleHoldMs, lookaheadBudgetMs);
    keyDelay.prepare (numChannels, gate1::latencySamples (true, sampleRate));
    input.prepare (sampleRate, numChannels);
    dryShare.configure (plugkit::glideTimeConstantSeconds * sampleRate, 1.0e-6);
    parallelDelay.prepare (numChannels, gate1::latencySamples (true, sampleRate));
    dryDelay.prepare (numChannels, gate1::latencySamples (true, sampleRate));
    dry.assign (static_cast<std::size_t> (numChannels), std::vector<float> (static_cast<std::size_t> (plugkit::runSamples)));
    dryPointers.assign (static_cast<std::size_t> (numChannels), nullptr);
    for (std::size_t ch = 0; ch < dry.size(); ++ch)
        dryPointers[ch] = dry[ch].data();
    heard.assign (static_cast<std::size_t> (numChannels), std::vector<float> (static_cast<std::size_t> (plugkit::runSamples)));
    heardPointers.assign (static_cast<std::size_t> (numChannels), nullptr);
    for (std::size_t ch = 0; ch < heard.size(); ++ch)
        heardPointers[ch] = heard[ch].data();
    // Glides of plugkit's time constant, each settled once within a millionth.
    listenShare.configure (plugkit::glideTimeConstantSeconds * sampleRate, 1.0e-6);
    bypassShare.configure (plugkit::glideTimeConstantSeconds * sampleRate, 1.0e-6);
    output.prepare (sampleRate, numChannels);
    autoGain.prepare (sampleRate, numChannels, numChannels);
    autoGainNow.store (0.0, std::memory_order_relaxed);
    runPosition = 0;
    inputPeak = outputPeak = 0.0f;
    smallestGain = 1.0;
    levels.prepare (sampleRate);
    keyTap.prepare (sampleRate);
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
    // The Gate keeps working under Global Bypass (plugkit's ADR 0003): what the output plays crossfades to the input,
    // and the Gain Reduction it would apply stays on the meters.
    return { .on = true,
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
             .lookaheadMs = current.lookaheadMs,
             .style = current.style };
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
    input.setSettings ({ current.inputGainDb, current.inputPan }, snap);
    plugkit::dynamics::glideTo (dryShare, std::clamp (1 - current.mix, 0.0, 1.0), snap);
    const auto eq = keyFilters();
    gate.setSettings (gateSettings(), current.detectionSource, eq, snap);
    plugkit::dynamics::glideTo (listenShare, current.keyListen ? 1.0 : 0.0, snap);
    plugkit::dynamics::glideTo (bypassShare, current.globalBypass ? 1.0 : 0.0, snap);
    applyOutput (snap);
}

void Engine::applyOutput (bool snap)
{
    output.setSettings (current.output, current.autoGain ? autoGain.correctionDb() : 0.0, snap);
}

plugkit::OutputLevel Engine::readOutputLevel (int channel)
{
    return channel >= 0 && channel < static_cast<int> (outputLevels.size()) ? outputLevels[static_cast<std::size_t> (channel)].read()
                                                                             : plugkit::OutputLevel {};
}

namespace
{
// A settled zero share never reads its reference. Keep the latency
// history current so the first sample of a later fade is still aligned.
void delayReference (plugkit::DelayLine& line, const plugkit::Smoother& share, ConstAudioBlock source, AudioBlock reference, int delay)
{
    if (share.isSettled() && share.value() == 0.0)
        line.write (source);
    else
        line.process (source, reference, delay);
}

float peakOf (const float* samples, int count)
{
    // Most pieces fill a run. Independent maxima break the serial
    // dependency across all 16 samples without reading past a split run.
    if (count == plugkit::runSamples)
    {
        std::array<float, 4> peaks {};
        for (std::size_t i = 0; i < plugkit::runSamples; ++i)
        {
            auto& lane = peaks[i % peaks.size()];
            lane = std::max (lane, std::isfinite (samples[i]) ? std::abs (samples[i]) : 0.0f);
        }
        return *std::max_element (peaks.begin(), peaks.end());
    }
    float peak = 0.0f;
    for (int i = 0; i < count; ++i)
        if (std::isfinite (samples[i]))
            peak = std::max (peak, std::abs (samples[i]));
    return peak;
}

double levelDb (float peak) { return std::max (plugkit::gainToDecibels (static_cast<double> (peak)), plugkit::levelFloorDb); }
} // namespace

void Engine::process (AudioBlock main, const ConstAudioBlock* sidechain)
{
    assert (main.numChannels <= static_cast<int> (heard.size()));
    assert (sidechain == nullptr || (sidechain->numChannels <= maxChannels && sidechain->numSamples == main.numSamples));
    std::array<float*, maxChannels> mainPointers {};
    std::array<const float*, maxChannels> sidechainPointers {};
    // A NaN or infinite sample on the track plays as silence, before anything reads it: the Gate would pass it on, and
    // the output meter and the host after it would show it. The detection stages silence the key's themselves.
    plugkit::silenceNonFinite (main);
    applyOutput (false);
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
    autoGainNow.store (autoGain.correctionDb(), std::memory_order_relaxed);
}

void Engine::processPiece (AudioBlock main, const ConstAudioBlock* sidechain)
{
    if (runPosition == 0)
        gate.startRun();
    // The input as it came in, delayed by the latency into time with the Gate's output, for Global Bypass to play.
    const AudioBlock dryPiece { dryPointers.data(), main.numChannels, main.numSamples };
    delayReference (dryDelay, bypassShare, { main.channels, main.numChannels, main.numSamples }, dryPiece, gate.latencySamples());

    input.process (main);
    for (int ch = 0; ch < main.numChannels; ++ch)
        inputPeak = std::max (inputPeak, peakOf (main.channels[ch], main.numSamples));
    const bool measure = measuring();
    if (measure)
        autoGain.measureInput ({ main.channels, main.numChannels, main.numSamples });
    // Reuse Key Listen scratch until the detector signal is collected below.
    const AudioBlock parallel { heardPointers.data(), main.numChannels, main.numSamples };
    delayReference (parallelDelay, dryShare, { main.channels, main.numChannels, main.numSamples }, parallel, gate.latencySamples());
    gate.process (main, sidechain, [this] (double g) { smallestGain = std::min (smallestGain, g); });

    plugkit::crossfade (dryShare, main, { parallel.channels, parallel.numChannels, parallel.numSamples });
    // The key, as the Gate heard it, from the input before it changed it: each main channel plays the detection channel
    // it follows, a mono key on both, and a stereo key on a mono track as the average of its two. The Gate's detection
    // signal ran ahead of the audio by its Gate Lookahead; delayed by the rest of the latency, it plays in time.
    const auto& keySignal = gate.detectionSignal();
    const AudioBlock heardPiece { heardPointers.data(), main.numChannels, main.numSamples };
    ConstAudioBlock key { keySignal.channels, keySignal.numChannels, main.numSamples };
    if (key.numChannels != main.numChannels)
    {
        for (int ch = 0; ch < main.numChannels; ++ch)
            for (int i = 0; i < main.numSamples; ++i)
                heardPiece.channels[ch][i] = key.numChannels == 1 ? key.channels[0][i] : 0.5f * (key.channels[0][i] + key.channels[1][i]);
        key = { heardPiece.channels, heardPiece.numChannels, heardPiece.numSamples };
    }
    keyTap.push (main.numSamples, [&] (int i) {
        return main.numChannels == 1 ? key.channels[0][i] : 0.5f * (key.channels[0][i] + key.channels[1][i]);
    });
    delayReference (keyDelay, listenShare, key, heardPiece, gate.latencySamples() - gate.detectionLeadSamples());

    // Key Listen fades the output to the key and back; let go and settled, the audio plays bit for bit.
    plugkit::crossfade (listenShare, main, { heardPiece.channels, heardPiece.numChannels, heardPiece.numSamples });

    if (measure)
        autoGain.measureOutput ({ main.channels, main.numChannels, main.numSamples });
    output.process (main);

    // Global Bypass fades the output to the input; settled, the input plays bit for bit, a latency late.
    plugkit::crossfade (bypassShare, main, { dryPiece.channels, dryPiece.numChannels, dryPiece.numSamples });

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
