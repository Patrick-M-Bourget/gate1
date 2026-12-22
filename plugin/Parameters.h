#pragma once

// gate1's host parameters: their IDs, which are permanent once released (hosts save sessions and automation by
// them), their layout, and the Engine's Settings read from them on the audio thread.

#include "Sources.h"
#include "gate1/Settings.h"

#include "plugkit/ui/OutputParameters.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>

namespace gate1::parameters
{

// The sound the Gate is set up for (Sources.h), which gives Gate Character its path.
inline constexpr const char* sourceId = "gate_source";
// The Gate's, in the order hosts list them.
inline constexpr const char* gateModeId = "gate_mode";
inline constexpr const char* thresholdId = "gate_threshold";
inline constexpr const char* rangeId = "gate_range";
inline constexpr const char* ratioId = "gate_ratio";
// Gate Character (0 Tight to 1 Natural) sets Gate Attack, Gate Hold and Gate Release together along the Gate Source's
// path (Sources.h); the three trims (-1 to +1, 0 none) nudge each from there.
inline constexpr const char* characterId = "gate_character";
inline constexpr const char* attackTrimId = "gate_attack_trim";
inline constexpr const char* holdTrimId = "gate_hold_trim";
inline constexpr const char* releaseTrimId = "gate_release_trim";
inline constexpr const char* kneeId = "gate_knee";
inline constexpr const char* hysteresisId = "gate_hysteresis";
inline constexpr const char* lookaheadOnId = "gate_lookahead_on";
inline constexpr const char* lookaheadId = "gate_lookahead";
// The key: what the Gate listens to, and its filters.
inline constexpr const char* detectionSourceId = "detection_source";
inline constexpr const char* keyHighPassOnId = "key_high_pass_on";
inline constexpr const char* keyHighPassId = "key_high_pass";
inline constexpr const char* keyLowPassOnId = "key_low_pass_on";
inline constexpr const char* keyLowPassId = "key_low_pass";
inline constexpr const char* keyFilterSlopeId = "key_filter_slope";
// The Output section's, plugkit's and eq1's (plugkit/ui/OutputParameters.h): Auto Gain, Output Gain, Output Pan, Pan
// Mode and Phase Invert. Output Gain keeps the ID it shipped with, now -inf to +36 dB.
inline constexpr const char* autoGainId = "auto_gain";
inline constexpr const char* outputGainId = "output_gain";
inline constexpr const char* outputPanId = "output_pan";
inline constexpr const char* panModeId = "pan_mode";
inline constexpr const char* phaseInvertId = "phase_invert";
// plugkit's: in no Preset or A/B side, and toggled by Cmd-B (plugkit/ui/PresetSettings.h).
inline constexpr const char* globalBypassId = "global_bypass";

juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

// Reads the Engine's Settings from the host parameters: lock-free, so the audio thread reads it once per block. Key
// Listen is no host parameter: the Plugin Shell sets it from the editor.
class SettingsReader
{
public:
    explicit SettingsReader (juce::AudioProcessorValueTreeState& parameters);
    Settings read() const;
    // Gate Attack, Gate Hold and Gate Release before the trims: where Gate Character sits on the Gate Source's path.
    Timing untrimmed() const;

private:
    std::atomic<float>* gateMode;
    std::atomic<float>* threshold;
    std::atomic<float>* range;
    std::atomic<float>* ratio;
    std::atomic<float>* source;
    std::atomic<float>* character;
    std::atomic<float>* attackTrim;
    std::atomic<float>* holdTrim;
    std::atomic<float>* releaseTrim;
    std::atomic<float>* knee;
    std::atomic<float>* hysteresis;
    std::atomic<float>* lookaheadOn;
    std::atomic<float>* lookahead;
    std::atomic<float>* detectionSource;
    std::atomic<float>* keyHighPassOn;
    std::atomic<float>* keyHighPass;
    std::atomic<float>* keyLowPassOn;
    std::atomic<float>* keyLowPass;
    std::atomic<float>* keyFilterSlope;
    plugkit::ui::OutputParameterReader output;
    std::atomic<float>* globalBypass;
    std::atomic<float> *inputGain, *inputPan, *mix;
};

} // namespace gate1::parameters
