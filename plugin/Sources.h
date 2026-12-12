#pragma once

// The sounds gate1 is set up for, Gate Source: Drums, Vocals, Guitar and Bass. Picking one writes that sound's starting
// settings, so someone new to gates gets a sensible Gate before turning anything; Gate Threshold and Gate Range (Depth)
// are left as they are, as they depend on the recording. Each Source also gives the Character control its range: from
// Tight (fast attack, short hold, short release: a snappy cut) to Natural (slower, longer: a smooth fade), moving Gate
// Attack, Gate Hold and Gate Release together on a log scale.

#include <juce_core/juce_core.h>

#include <optional>

namespace gate1
{

enum class Source
{
    drums,
    vocals,
    guitar,
    bass,
};

inline constexpr int sourceCount = 4;

// The Sources' names, in their order, which sessions save by index: it never changes.
juce::StringArray sourceNames();

// Gate Attack, Gate Hold and Gate Release, in ms.
struct Timing
{
    double attackMs = 0.0, holdMs = 0.0, releaseMs = 0.0;
};

// What picking a Source writes, besides the Source itself: the timing at the middle of its Character range, and these.
struct SourceSettings
{
    Timing tight, natural; // Character's two ends
    double ratio = 0.0;    // infinite for a full gate
    double kneeDb = 0.0;
    double hysteresisDb = 0.0;
    bool keyHighPassOn = false;
    double keyHighPassHz = 100.0;
    bool keyLowPassOn = false;
    double keyLowPassHz = 10000.0;
};

const SourceSettings& settingsOf (Source source);

// The middle of the Character range, where picking a Source leaves it.
inline constexpr double defaultCharacter = 0.5;

// The timing at character (0 Tight, 1 Natural) for source: each of Gate Attack, Gate Hold and Gate Release between
// its Tight and Natural values on a log scale.
Timing timingAt (Source source, double character);

// Where timing sits on source's Character range, or nothing when it is off it (Gate Attack, Gate Hold and Gate Release
// set apart from one another, or past an end): the editor then reads "Custom".
std::optional<double> characterOf (Source source, Timing timing);

} // namespace gate1
