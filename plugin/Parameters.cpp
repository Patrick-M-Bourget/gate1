#include "Parameters.h"

#include "Sources.h"
#include "plugkit/ui/ParameterTable.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace gate1::parameters
{

namespace
{

namespace table = plugkit::ui::parameterTable;
using table::fixedText;
using table::linear;

// Gate Ratio, 1.5:1 to ∞:1: the travel is even in 1 - 1/Gate Ratio, the share of each dB under Gate Threshold the
// expander takes off, from 1.5:1's third at the bottom to all of it at the top. So ∞:1, the hard gate, sits at the
// top, reached exactly, and the expander Ratios get the most travel (2:1 at a quarter, 4:1 at five eighths). The
// maths runs in double, as plugkit's logarithmic travel does.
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

} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    namespace ranges = parameterRanges;
    using table::Bool;
    using table::Choice;
    using table::Float;
    const Settings defaults;
    const auto trim = [] (const juce::String& id, const juce::String& name) {
        return Float { id, name, linear (trimLow, trimHigh), 0.0, trimText() };
    };
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    table::addTo (layout, {
        // Gate Source first: the sound the Gate is set up for. It gives Gate Character its path; picking one in the editor
        // writes that sound's starting settings (Sources.h).
        Choice { sourceId, "Gate Source", sourceNames(), 0 },
        // The choices are GateMode's and DetectionSource's, in their order, which sessions save by index: it never changes.
        Choice { gateModeId, "Gate Mode", { "Gate", "Duck" }, static_cast<int> (defaults.gateMode) },
        Float { thresholdId, "Gate Threshold", linear (ranges::threshold), defaults.thresholdDb, fixedText (2, "dB") },
        Float { rangeId, "Gate Range", linear (ranges::range), defaults.rangeDb, fixedText (2, "dB") },
        Float { ratioId, "Gate Ratio", ratioRange(), defaults.ratio, ratioText() },
        Float { characterId, "Gate Character", linear (0.0, 1.0), defaultCharacter, characterText() },
        trim (attackTrimId, "Gate Attack Trim"),
        trim (holdTrimId, "Gate Hold Trim"),
        trim (releaseTrimId, "Gate Release Trim"),
        Float { kneeId, "Gate Knee", linear (ranges::knee), defaults.kneeDb, fixedText (2, "dB") },
        Float { hysteresisId, "Hysteresis", linear (ranges::hysteresis), defaults.hysteresisDb, fixedText (2, "dB") },
        Bool { lookaheadOnId, "Gate Lookahead On", defaults.lookaheadOn },
        Float { lookaheadId, "Gate Lookahead", linear (ranges::lookahead), defaults.lookaheadMs, fixedText (2, "ms") },
        Choice { detectionSourceId, "Detection Source", { "Internal", "External" }, static_cast<int> (defaults.detectionSource) },
        Bool { keyHighPassOnId, "Key High-Pass", defaults.keyHighPassOn },
        Float { keyHighPassId, "Key High-Pass Frequency", table::logarithmic (ranges::keyHighPass), defaults.keyHighPassHz, fixedText (1, "Hz") },
        Bool { keyLowPassOnId, "Key Low-Pass", defaults.keyLowPassOn },
        Float { keyLowPassId, "Key Low-Pass Frequency", table::logarithmic (ranges::keyLowPass), defaults.keyLowPassHz, fixedText (1, "Hz") },
        // The choices are keyFilterSlopes', in their order, which sessions save by index: it never changes.
        Choice { keyFilterSlopeId, "Key Filter Slope", { "12", "24", "48" }, 0, true, "dB/oct" },
    });
    plugkit::ui::addOutputParameters (layout);
    table::addTo (layout, { Bool { globalBypassId, "Global Bypass", defaults.globalBypass } });
    plugkit::ui::addInputParameters (layout);
    plugkit::ui::addMixParameter (layout);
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
      output (parameters),
      globalBypass (parameters.getRawParameterValue (globalBypassId)),
      inputGain (parameters.getRawParameterValue ("input_gain")),
      inputPan (parameters.getRawParameterValue ("input_pan")),
      mix (parameters.getRawParameterValue ("mix"))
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
             .output = output.read(),
             .autoGain = output.autoGain(),
             .globalBypass = on (globalBypass),
             .inputGainDb = plain (inputGain),
             .inputPan = plain (inputPan) / 100.0,
             .mix = plain (mix) / 100.0 };
}

} // namespace gate1::parameters
