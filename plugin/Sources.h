#pragma once

// The sounds gate1 is set up for, Gate Source: Drums, Vocals, Guitar and Bass. Picking one writes that sound's starting
// settings, so someone new to gates gets a sensible Gate before turning anything; Gate Threshold and Gate Range (Depth)
// are left as they are, as they depend on the recording.
//
// Each Source also gives Gate Character its path, from Tight (fast attack, short hold, short release: a snappy cut) to
// Natural (slower, longer: a smooth fade). The path runs through every Factory Preset for that sound, so a Preset is a
// point on the knob and loading it moves the knob there: Character always tells the truth. Gate Attack Trim, Gate Hold
// Trim and Gate Release Trim then nudge each time up or down from wherever Character is, in the advanced row.

#include <juce_core/juce_core.h>

#include <array>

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

// A point on a Source's Character path: where it sits (0 Tight, 1 Natural) and the timing there.
struct Knot
{
    double character = 0.0;
    Timing timing;
};

inline constexpr int maxKnots = 5;

// What picking a Source writes, besides the Source itself, and its Character path.
struct SourceSettings
{
    // The path's points, from Character 0 to Character 1, in order; Gate Attack, Gate Hold and Gate Release each move
    // on a log scale between neighbours, and never back the other way.
    std::array<Knot, maxKnots> knots {};
    int knotCount = 0;
    double ratio = 0.0; // infinite for a full gate
    double kneeDb = 0.0;
    double hysteresisDb = 0.0;
    bool keyHighPassOn = false;
    double keyHighPassHz = 100.0;
    bool keyLowPassOn = false;
    double keyLowPassHz = 10000.0;
};

const SourceSettings& settingsOf (Source source);

// The middle of the Character path, where picking a Source leaves it.
inline constexpr double defaultCharacter = 0.5;

// The timing at character (0 Tight, 1 Natural) on source's path. Cheap enough for the audio thread.
Timing timingAt (Source source, double character);

// How far a trim moves its time: a trim of t multiplies it by trimBase^t, so -1 to +1 is a quarter to four times.
inline constexpr double trimBase = 4.0;
inline constexpr double trimLow = -1.0, trimHigh = 1.0;

// Gate Attack Trim, Gate Hold Trim and Gate Release Trim (-1 to +1, 0 no change).
struct Trims
{
    double attack = 0.0, hold = 0.0, release = 0.0;
};

// timing with trims applied, each time kept inside its parameter range (Settings.h).
Timing trimmed (Timing timing, Trims trims);

// The trim that moves base to wanted, kept between trimLow and trimHigh.
double trimFor (double baseMs, double wantedMs);

} // namespace gate1
