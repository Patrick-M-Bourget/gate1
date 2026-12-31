#pragma once

// gate1's DSP Engine: plain C++, with no JUCE (tests/engine/NoJuce.cmake checks it). The audio goes through plugkit's
// Gate (plugkit/Gate.h), then Key Listen, then the Output section (plugkit's OutputStage, eq1's: Output Gain plus Auto
// Gain, Output Pan in its Pan Mode and Phase Invert), each gliding to its new level (plugkit's Smoother), with Global
// Bypass over all three: it crossfades the output to the input, delayed into time, while the Gate keeps working
// underneath, so the meters still show what it would do (plugkit's ADR 0003). The Plugin Shell (plugin/) owns one, and
// feeds it its Settings, its audio and its Sidechain on the audio thread.
//
// Key Listen plays the Gate's own detection signal (plugkit's GateStage::detectionSignal()), the key after the key
// filters exactly as the Gate heard it. With Gate Lookahead on, it is delayed by the latency less how far the Gate
// heard ahead, so it plays in time with the audio.
//
// Auto Gain is plugkit's MeasuredAutoGain: the input's loudness against what the Gate gives, measured while Global
// Bypass and Key Listen are off, handed to the Output section as gain on top of Output Gain. Off by default.
//
// The level taps: the Output Level is read with readOutputLevel(), and the level history, a LevelRecord for each
// 16-sample run of plugkit's run grid, with readLevels() and skipLevels(), each from one reader thread (the editor's).

#include "gate1/Settings.h"

#include "plugkit/AudioBlock.h"
#include "plugkit/DelayLine.h"
#include "plugkit/Detection.h"
#include "plugkit/Gate.h"
#include "plugkit/MeasuredAutoGain.h"
#include "plugkit/OutputLevel.h"
#include "plugkit/OutputLevelTap.h"
#include "plugkit/OutputStage.h"
#include "plugkit/RunGrid.h"
#include "plugkit/TapRing.h"
#include "plugkit/Smoother.h"

#include <array>
#include <atomic>
#include <cstddef>
#include <vector>

namespace gate1
{

using plugkit::AudioBlock;
using plugkit::ConstAudioBlock;

// One 16-sample run's levels, as the Level and Gain Reduction Graph and the Gain Reduction meter show them: the peak
// Input Level (before the Gate) and Output Level (after Output Gain) over every channel, in dBFS down to
// plugkit::levelFloorDb, and the most Gain Reduction the Gate applied, in dB, 0 for none.
struct LevelRecord
{
    double inputDb = plugkit::levelFloorDb, outputDb = plugkit::levelFloorDb, gainReductionDb = 0.0;
};

class Engine
{
public:
    // Before the first block, and whenever the sample rate, the most samples a block holds, or the main channels (1
    // or 2) change. Allocates whatever process() needs. Everything jumps to the current settings.
    void prepare (double sampleRate, int maximumBlockSize, int numChannels);

    // The settings for the next block onward. Audio thread; allocates nothing.
    void setSettings (const Settings& settings);
    // Same thread only, after processing a nonempty block on a private replay.
    double heldDetectorDb() const noexcept { return gate.heldDetectorDb(); }

    void clearAuditionFade() noexcept { listenShare.reset (0.0); }
    const Settings& settings() const { return current; }

    // Plays main in place, listening to the Sidechain's block (or none), which holds as many samples and 1 or 2
    // channels. A NaN or infinite sample on either plays, or is heard, as silence. Audio thread; allocates nothing.
    void process (AudioBlock main, const ConstAudioBlock* sidechain);

    // The delay on the audio, in samples: the Lookahead budget while Gate Lookahead is on, else 0. It follows the
    // settings handed over and is the same as latencySamples() in Settings.h at the prepared sample rate.
    int latencySamples() const { return gate.latencySamples(); }

    // The Output Level of main channel (0 or 1) since the last read: its peak, which this read resets, and its RMS
    // over the last 300 ms. One reader thread.
    plugkit::OutputLevel readOutputLevel (int channel);

    // Copies up to maxRecords runs played since the last read, oldest first, and returns how many. One reader thread;
    // when it falls behind, the history holds levelHistoryCapacity() records and drops new ones.
    int readLevels (LevelRecord* destination, int maxRecords) { return levels.pop (destination, maxRecords); }
    // Filtered key samples for the detector EQ analyzer.
    int keySpectrumCapacity() const { return keyTap.capacity(); }
    void skipKeySpectrum() { keyTap.skip(); }
    int readKeySpectrum (float* outputSamples, int count) { return keyTap.pop (outputSamples, count); }
    // Drops what the level history holds, so the next readLevels() copies only runs completed after this.
    void skipLevels() { levels.skip(); }
    // The most one readLevels() can return, at the sample rate last prepared.
    int levelHistoryCapacity() const { return levels.capacity(); }

    // Auto Gain's correction now, in dB: what the Output section adds to Output Gain while Auto Gain is on. Any thread.
    double autoGainDb() const { return autoGainNow.load (std::memory_order_relaxed); }

private:
    // The Gate's settings and its Detection EQ, from the current settings.
    plugkit::dynamics::GateSettings gateSettings() const;
    plugkit::dynamics::DetectionEq keyFilters() const;
    // Hands the current settings to every stage, at once with snap.
    void apply (bool snap);
    // A piece of at most a run, from the run grid's runPosition.
    void processPiece (AudioBlock main, const ConstAudioBlock* sidechain);
    // Hands the Output section its settings and, while Auto Gain is on, its correction. Global Bypass leaves the
    // section as it is underneath and crossfades past it.
    void applyOutput (bool snap);
    // Whether Auto Gain measures now: not while Global Bypass or Key Listen changes what the output plays.
    bool measuring() const { return ! current.globalBypass && ! current.keyListen; }

    Settings current;
    plugkit::dynamics::GateStage gate;
    plugkit::DelayLine keyDelay;           // delays the Gate's detection signal into time with the audio, for Key Listen
    plugkit::Smoother listenShare;         // 0 plays the audio, 1 the key
    plugkit::InputStage input;
    plugkit::Smoother dryShare;
    plugkit::DelayLine parallelDelay;
    plugkit::OutputStage output;
    plugkit::MeasuredAutoGain autoGain;
    std::atomic<double> autoGainNow { 0.0 };
    plugkit::Smoother bypassShare;         // 0 plays the processed audio, 1 the input (Global Bypass)
    plugkit::DelayLine dryDelay;           // delays the input into time with the Gate's output, for Global Bypass
    std::vector<std::vector<float>> dry;   // per main channel, a run of the delayed input
    std::vector<float*> dryPointers;
    std::vector<std::vector<float>> heard; // per main channel, a run of the key as Key Listen plays it
    std::vector<float*> heardPointers;
    int runPosition = 0;

    // The run in progress's levels, as linear peaks and the Gate's smallest gain, and where they go at its end.
    float inputPeak = 0.0f, outputPeak = 0.0f;
    double smallestGain = 1.0;
    plugkit::TapRing<float, 1> keyTap;
    plugkit::TapRing<LevelRecord, plugkit::runSamples> levels;
    std::array<plugkit::OutputLevelTap, 2> outputLevels;
};

} // namespace gate1
