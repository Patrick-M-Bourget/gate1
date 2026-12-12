#include "Parameters.h"

#include "Sources.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace gate1::parameters
{

namespace
{

// A range that moves evenly.
juce::NormalisableRange<float> linearRange (ParameterRange range)
{
    return { static_cast<float> (range.low), static_cast<float> (range.high) };
}

// A range that moves evenly in log space, as times and frequencies are heard: each doubling takes the same travel.
// The maths runs in double, so a value set by the host survives save and reload exactly. As comp1's.
juce::NormalisableRange<float> logRange (ParameterRange range)
{
    return { static_cast<float> (range.low),
             static_cast<float> (range.high),
             [] (float start, float end, float normalised) {
                 return static_cast<float> (start * std::pow (double { end } / start, double { normalised }));
             },
             [] (float start, float end, float value) {
                 return static_cast<float> (std::log (double { value } / start) / std::log (double { end } / start));
             },
             [] (float, float, float value) { return value; } };
}

// Gate Ratio, 1.5:1 to ∞:1: the travel is even in 1 - 1/Gate Ratio, the share of each dB under Gate Threshold the
// expander takes off, from 1.5:1's third at the bottom to all of it at the top. So ∞:1, the hard gate, sits at the
// top, reached exactly, and the expander Ratios get the most travel (2:1 at a quarter, 4:1 at five eighths). The
// maths runs in double, as logRange's does.
juce::NormalisableRange<float> ratioRange()
{
    // 1/1.5: how much of 1 - 1/Gate Ratio lies between 1.5:1's third and all of it.
    static constexpr double span = 1.0 / parameterRanges::ratio.low;
    return { static_cast<float> (parameterRanges::ratio.low),
             std::numeric_limits<float>::infinity(),
             [] (float, float, float normalised) {
                 if (normalised >= 1.0f)
                     return std::numeric_limits<float>::infinity();
                 return static_cast<float> (1.0 / (span * (1.0 - double { normalised })));
             },
             [] (float, float, float value) {
                 if (std::isinf (value))
                     return 1.0f;
                 return static_cast<float> (std::clamp (1.0 - 1.0 / (span * double { value }), 0.0, 1.0));
             },
             [] (float, float, float value) {
                 return std::isinf (value) ? value : std::max (value, static_cast<float> (parameterRanges::ratio.low));
             } };
}

// Fixed-precision text, so value -> text -> value -> text round-trips.
juce::AudioParameterFloatAttributes withText (int decimals, const juce::String& label)
{
    return juce::AudioParameterFloatAttributes()
        .withLabel (label)
        .withStringFromValueFunction ([decimals] (float value, int) { return juce::String (value, decimals); })
        .withValueFromStringFunction ([] (const juce::String& text) { return text.getFloatValue(); });
}

// Gate Character's text: 0.00 to 1.00, Tight to Natural.
juce::AudioParameterFloatAttributes characterText()
{
    return juce::AudioParameterFloatAttributes()
        .withStringFromValueFunction ([] (float value, int) { return juce::String (value, 2); })
        .withValueFromStringFunction ([] (const juce::String& text) { return text.getFloatValue(); });
}

// A trim's text: how many times it multiplies its time, "x0.25" to "x4.00", which reads back to the same trim.
juce::AudioParameterFloatAttributes trimText()
{
    return juce::AudioParameterFloatAttributes()
        .withStringFromValueFunction ([] (float value, int) { return "x" + juce::String (std::pow (trimBase, double { value }), 2); })
        .withValueFromStringFunction ([] (const juce::String& text) {
            const double times = text.trim().trimCharactersAtStart ("x").getDoubleValue();
            return times > 0.0 ? static_cast<float> (std::clamp (std::log (times) / std::log (trimBase), trimLow, trimHigh)) : 0.0f;
        });
}

// Gate Ratio's text: ∞ at the top, which inf reads as too.
juce::AudioParameterFloatAttributes ratioText()
{
    static const juce::String infinitySign { juce::CharPointer_UTF8 ("\xe2\x88\x9e") };
    return juce::AudioParameterFloatAttributes()
        .withLabel (":1")
        .withStringFromValueFunction ([] (float value, int) { return std::isinf (value) ? infinitySign : juce::String (value, 2); })
        .withValueFromStringFunction ([] (const juce::String& text) {
            const auto trimmed = text.trim();
            if (trimmed == infinitySign || trimmed.equalsIgnoreCase ("inf"))
                return std::numeric_limits<float>::infinity();
            return trimmed.getFloatValue();
        });
}

std::unique_ptr<juce::AudioParameterFloat> floatParameter (const char* id,
                                                           const juce::String& name,
                                                           juce::NormalisableRange<float> range,
                                                           double defaultValue,
                                                           juce::AudioParameterFloatAttributes attributes)
{
    return std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id, 1 }, name, std::move (range), static_cast<float> (defaultValue), std::move (attributes));
}

std::unique_ptr<juce::AudioParameterBool> onOff (const char* id, const juce::String& name, bool defaultValue)
{
    return std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id, 1 }, name, defaultValue);
}

} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    namespace ranges = parameterRanges;
    const Settings defaults;
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    // Gate Source first: the sound the Gate is set up for. It gives Gate Character its path; picking one in the editor
    // writes that sound's starting settings (Sources.h).
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { sourceId, 1 }, "Gate Source", sourceNames(), 0));
    // The choices are GateMode's and DetectionSource's, in their order, which sessions save by index: it never changes.
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { gateModeId, 1 },
                                                              "Gate Mode",
                                                              juce::StringArray { "Gate", "Duck" },
                                                              static_cast<int> (defaults.gateMode)),
                floatParameter (thresholdId, "Gate Threshold", linearRange (ranges::threshold), defaults.thresholdDb, withText (2, "dB")),
                floatParameter (rangeId, "Gate Range", linearRange (ranges::range), defaults.rangeDb, withText (2, "dB")),
                floatParameter (ratioId, "Gate Ratio", ratioRange(), defaults.ratio, ratioText()),
                floatParameter (characterId, "Gate Character", { 0.0f, 1.0f }, defaultCharacter, characterText()),
                floatParameter (attackTrimId, "Gate Attack Trim", { static_cast<float> (trimLow), static_cast<float> (trimHigh) }, 0.0, trimText()),
                floatParameter (holdTrimId, "Gate Hold Trim", { static_cast<float> (trimLow), static_cast<float> (trimHigh) }, 0.0, trimText()),
                floatParameter (releaseTrimId, "Gate Release Trim", { static_cast<float> (trimLow), static_cast<float> (trimHigh) }, 0.0, trimText()),
                floatParameter (kneeId, "Gate Knee", linearRange (ranges::knee), defaults.kneeDb, withText (2, "dB")),
                floatParameter (hysteresisId, "Hysteresis", linearRange (ranges::hysteresis), defaults.hysteresisDb, withText (2, "dB")),
                onOff (lookaheadOnId, "Gate Lookahead On", defaults.lookaheadOn),
                floatParameter (lookaheadId, "Gate Lookahead", linearRange (ranges::lookahead), defaults.lookaheadMs, withText (2, "ms")),
                std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { detectionSourceId, 1 },
                                                              "Detection Source",
                                                              juce::StringArray { "Internal", "External" },
                                                              static_cast<int> (defaults.detectionSource)),
                onOff (keyHighPassOnId, "Key High-Pass", defaults.keyHighPassOn),
                floatParameter (keyHighPassId, "Key High-Pass Frequency", logRange (ranges::keyHighPass), defaults.keyHighPassHz, withText (1, "Hz")),
                onOff (keyLowPassOnId, "Key Low-Pass", defaults.keyLowPassOn),
                floatParameter (keyLowPassId, "Key Low-Pass Frequency", logRange (ranges::keyLowPass), defaults.keyLowPassHz, withText (1, "Hz")),
                // The choices are keyFilterSlopes', in their order, which sessions save by index: it never changes.
                std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { keyFilterSlopeId, 1 },
                                                              "Key Filter Slope",
                                                              juce::StringArray { "12", "24", "48" },
                                                              0,
                                                              juce::AudioParameterChoiceAttributes().withLabel ("dB/oct")),
                floatParameter (outputGainId, "Output Gain", linearRange (ranges::outputGain), defaults.outputGainDb, withText (2, "dB")),
                onOff (globalBypassId, "Global Bypass", defaults.globalBypass));
    return layout;
}

SettingsReader::SettingsReader (juce::AudioProcessorValueTreeState& parameters)
    : gateMode (parameters.getRawParameterValue (gateModeId)),
      threshold (parameters.getRawParameterValue (thresholdId)),
      range (parameters.getRawParameterValue (rangeId)),
      ratio (parameters.getRawParameterValue (ratioId)),
      source (parameters.getRawParameterValue (sourceId)),
      character (parameters.getRawParameterValue (characterId)),
      attackTrim (parameters.getRawParameterValue (attackTrimId)),
      holdTrim (parameters.getRawParameterValue (holdTrimId)),
      releaseTrim (parameters.getRawParameterValue (releaseTrimId)),
      knee (parameters.getRawParameterValue (kneeId)),
      hysteresis (parameters.getRawParameterValue (hysteresisId)),
      lookaheadOn (parameters.getRawParameterValue (lookaheadOnId)),
      lookahead (parameters.getRawParameterValue (lookaheadId)),
      detectionSource (parameters.getRawParameterValue (detectionSourceId)),
      keyHighPassOn (parameters.getRawParameterValue (keyHighPassOnId)),
      keyHighPass (parameters.getRawParameterValue (keyHighPassId)),
      keyLowPassOn (parameters.getRawParameterValue (keyLowPassOnId)),
      keyLowPass (parameters.getRawParameterValue (keyLowPassId)),
      keyFilterSlope (parameters.getRawParameterValue (keyFilterSlopeId)),
      outputGain (parameters.getRawParameterValue (outputGainId)),
      globalBypass (parameters.getRawParameterValue (globalBypassId))
{
}

Timing SettingsReader::untrimmed() const
{
    const int index = std::clamp (static_cast<int> (std::lround (source->load())), 0, sourceCount - 1);
    return timingAt (static_cast<Source> (index), static_cast<double> (character->load()));
}

Settings SettingsReader::read() const
{
    const auto plain = [] (const std::atomic<float>* value) { return static_cast<double> (value->load()); };
    const auto timing = trimmed (untrimmed(), { plain (attackTrim), plain (holdTrim), plain (releaseTrim) });
    const auto on = [] (const std::atomic<float>* value) { return value->load() >= 0.5f; };
    const auto choice = [] (const std::atomic<float>* value) { return static_cast<int> (std::lround (value->load())); };
    return { .gateMode = choice (gateMode) == 1 ? plugkit::dynamics::GateMode::Duck : plugkit::dynamics::GateMode::Gate,
             .thresholdDb = plain (threshold),
             .rangeDb = plain (range),
             .ratio = plain (ratio),
             .attackMs = timing.attackMs,
             .holdMs = timing.holdMs,
             .releaseMs = timing.releaseMs,
             .kneeDb = plain (knee),
             .hysteresisDb = plain (hysteresis),
             .lookaheadOn = on (lookaheadOn),
             .lookaheadMs = plain (lookahead),
             .detectionSource = choice (detectionSource) == 1 ? plugkit::dynamics::DetectionSource::External
                                                              : plugkit::dynamics::DetectionSource::Internal,
             .keyHighPassOn = on (keyHighPassOn),
             .keyHighPassHz = plain (keyHighPass),
             .keyLowPassOn = on (keyLowPassOn),
             .keyLowPassHz = plain (keyLowPass),
             .keyFilterSlope = parameterRanges::keyFilterSlopes[static_cast<std::size_t> (std::clamp (choice (keyFilterSlope), 0, 2))],
             .outputGainDb = plain (outputGain),
             .globalBypass = on (globalBypass) };
}

} // namespace gate1::parameters
