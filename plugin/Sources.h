#pragma once

// The sounds gate1 is set up for, Gate Source: Drums, Vocals, Guitar and Bass. Picking one writes that sound's starting
// settings, so someone new to gates gets a sensible Gate before turning anything; Gate Threshold and Gate Range (Depth)
// are left as they are, as they depend on the recording.
//
// Each Source also gives Gate Character its path, from Tight (fast attack, short hold, short release: a snappy cut) to
// Natural (slower, longer: a smooth fade). The path runs through every Factory Preset for that sound, so a Preset is a
// point on the knob and loading it moves the knob there: Character always tells the truth. Gate Attack Trim, Gate Hold
// Trim and Gate Release Trim then nudge each time up or down from wherever Character is, in the Timing group.

#include <juce_core/juce_core.h>

#include "plugkit/GateSource.h"

namespace gate1
{

using plugkit::gateSource::Source;
using plugkit::gateSource::Timing;
using plugkit::gateSource::Knot;
using plugkit::gateSource::SourceSettings;
using plugkit::gateSource::sourceCount;
using plugkit::gateSource::maxKnots;
using plugkit::gateSource::settingsOf;
using plugkit::gateSource::timingAt;

juce::StringArray sourceNames();

// The middle of the Character path, where picking a Source leaves it.
inline constexpr double defaultCharacter = 0.5;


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
