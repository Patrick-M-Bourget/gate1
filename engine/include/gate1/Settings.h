#pragma once

#include "plugkit/InputStage.h"

// What the Engine plays with: the settings the Plugin Shell reads from its host parameters once per block and hands to
// the audio thread. Plain C++, as the whole Engine is.

#include "plugkit/Detection.h"
#include "plugkit/Gate.h"
#include "plugkit/OutputStage.h"

#include <array>
#include <cmath>
#include <limits>

namespace gate1
{

// A parameter's range, in its own unit: the one place it is written, which the Plugin Shell's parameters and the
// Engine's tests read.
struct ParameterRange
{
    double low, high;
};

namespace parameterRanges
{
// Gate Threshold, in dB.
inline constexpr ParameterRange threshold { -80.0, 0.0 };
// Gate Range, in dB: how far the closed Gate lowers the audio, or Duck lowers it while the key is loud.
inline constexpr ParameterRange range { 0.0, 90.0 };
// Gate Ratio, :1. Its top, infinity, is the hard gate.
inline constexpr ParameterRange ratio { 1.5, std::numeric_limits<double>::infinity() };
// Gate Attack, in ms.
inline constexpr ParameterRange attack { 0.01, 100.0 };
// Gate Hold, in ms.
inline constexpr ParameterRange hold { 0.0, 2000.0 };
// Gate Release, in ms.
inline constexpr ParameterRange release { 5.0, 4000.0 };
// Gate Knee, in dB.
inline constexpr ParameterRange knee { 0.0, 24.0 };
// Hysteresis, in dB: how far under Gate Threshold the level falls before the Gate closes.
inline constexpr ParameterRange hysteresis { 0.0, 12.0 };
// Gate Lookahead, in ms: up to the Lookahead budget.
inline constexpr ParameterRange lookahead { 0.0, 10.0 };
// The Key High-Pass's frequency, in Hz.
inline constexpr ParameterRange keyHighPass { 20.0, 4000.0 };
// The Key Low-Pass's frequency, in Hz.
inline constexpr ParameterRange keyLowPass { 250.0, 20000.0 };
// The key filters' slopes, in dB/oct, as Key Filter Slope offers them: both filters take the one picked.
inline constexpr std::array<double, 3> keyFilterSlopes { 12.0, 24.0, 48.0 };
} // namespace parameterRanges

// The Lookahead budget, in ms: the most Gate Lookahead can be, and the delay on the audio while Gate Lookahead is on.
inline constexpr double lookaheadBudgetMs = parameterRanges::lookahead.high;

// The latency the Plugin Shell reports at sampleRate: the Lookahead budget with Gate Lookahead on, none with it off.
// Rounded as plugkit's GateStage rounds it, so the two are always the same number of samples.
inline int latencySamples (bool lookaheadOn, double sampleRate)
{
    return lookaheadOn ? static_cast<int> (std::lround (lookaheadBudgetMs * sampleRate / 1000.0)) : 0;
}

struct Settings
{
    // Gate lowers the audio while the key is quiet; Duck lowers it while the key is loud.
    plugkit::dynamics::GateMode gateMode = plugkit::dynamics::GateMode::Gate;
    double thresholdDb = -40.0;
    double rangeDb = 40.0;
    // Gate Ratio, :1; infinity is the hard gate. Gate Ratio and Gate Knee do nothing in Duck.
    double ratio = std::numeric_limits<double>::infinity();
    double attackMs = 1.0;
    double holdMs = 20.0;
    double releaseMs = 100.0;
    double kneeDb = 0.0;
    double hysteresisDb = 6.0;
    // Gate Lookahead switched on: the audio is delayed by the Lookahead budget, and the Gate hears it lookaheadMs early.
    bool lookaheadOn = false;
    double lookaheadMs = 2.0;
    // What the Gate listens to: the main input (Internal) or the Sidechain (External).
    plugkit::dynamics::DetectionSource detectionSource = plugkit::dynamics::DetectionSource::Internal;
    // The key filters: the Detection EQ's high-pass and low-pass, shaping only what the Gate hears.
    bool keyHighPassOn = false;
    double keyHighPassHz = 100.0;
    bool keyLowPassOn = false;
    double keyLowPassHz = 10000.0;
    // Key Filter Slope: both key filters' slope, in dB/oct (parameterRanges::keyFilterSlopes).
    double keyFilterSlope = 12.0;
    // Key Listen: plays what the Gate hears in place of the output. Held by the editor, never saved.
    bool keyListen = false;
    // The Output section, plugkit's and eq1's: Output Gain (-infinity to +36 dB), Output Pan, Pan Mode and Phase
    // Invert, last of all (plugkit's OutputStage).
    plugkit::OutputSettings output;
    // Auto Gain: the output brought back to the input's loudness, as plugkit's MeasuredAutoGain measures it, with
    // Output Gain a trim on top. Off by default.
    bool autoGain = false;
    // Global Bypass, or the host's bypass: the output crossfades to the input as it is, while the Gate keeps working
    // underneath for the meters. With Gate Lookahead on it keeps its latency, so the bypassed audio stays in time.
    bool globalBypass = false;
    double inputGainDb = 0, inputPan = 0;
    double mix = 1;
    plugkit::dynamics::GateStyle style = plugkit::dynamics::GateStyle::Classic;

#if defined(__GNUC__)
    #pragma GCC diagnostic push
    #pragma GCC diagnostic ignored "-Wfloat-equal" // exactly equal: settings that changed nothing are skipped
#endif
    bool operator== (const Settings&) const = default;
#if defined(__GNUC__)
    #pragma GCC diagnostic pop
#endif
};

} // namespace gate1
