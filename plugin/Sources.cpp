#include "Sources.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace gate1
{

namespace
{
constexpr double inf = std::numeric_limits<double>::infinity();

// Drums' middle is the plugin's defaults (Gate Attack 1 ms, Gate Hold 20 ms, Gate Release 100 ms, a full gate, no key
// filter), so a new instance reads Drums at the middle of its Character. Vocals expand gently with a soft knee and a key
// High-Pass under the voice; Guitar and Bass close fully with more Hysteresis, against the chatter of a decaying note,
// Guitar's key High-Pass under the guitar and Bass's key Low-Pass over it (the factory noise gates' choices).
const std::array<SourceSettings, sourceCount> all { {
    { { 0.5, 10.0, 40.0 }, { 2.0, 40.0, 250.0 }, inf, 0.0, 6.0, false, 100.0, false, 10000.0 },
    { { 1.0, 25.0, 120.0 }, { 4.0, 100.0, 520.0 }, 2.0, 6.0, 6.0, true, 100.0, false, 10000.0 },
    { { 0.25, 20.0, 70.0 }, { 1.0, 80.0, 320.0 }, inf, 0.0, 8.0, true, 80.0, false, 10000.0 },
    { { 0.5, 30.0, 120.0 }, { 2.0, 120.0, 520.0 }, inf, 0.0, 8.0, false, 100.0, true, 1500.0 },
} };

double between (double tight, double natural, double share) { return tight * std::pow (natural / tight, share); }
double shareOf (double tight, double natural, double value) { return std::log (value / tight) / std::log (natural / tight); }

// How far apart the three timings' shares, or how far past an end, still read as on the range.
constexpr double tolerance = 0.02;
} // namespace

juce::StringArray sourceNames() { return { "Drums", "Vocals", "Guitar", "Bass" }; }

const SourceSettings& settingsOf (Source source) { return all[static_cast<size_t> (source)]; }

Timing timingAt (Source source, double character)
{
    const auto& s = settingsOf (source);
    const double c = juce::jlimit (0.0, 1.0, character);
    return { between (s.tight.attackMs, s.natural.attackMs, c), between (s.tight.holdMs, s.natural.holdMs, c),
             between (s.tight.releaseMs, s.natural.releaseMs, c) };
}

std::optional<double> characterOf (Source source, Timing timing)
{
    if (timing.attackMs <= 0.0 || timing.holdMs <= 0.0 || timing.releaseMs <= 0.0)
        return std::nullopt;
    const auto& s = settingsOf (source);
    const std::array shares { shareOf (s.tight.attackMs, s.natural.attackMs, timing.attackMs),
                              shareOf (s.tight.holdMs, s.natural.holdMs, timing.holdMs),
                              shareOf (s.tight.releaseMs, s.natural.releaseMs, timing.releaseMs) };
    double low = shares[0], high = shares[0], sum = 0.0;
    for (const double share : shares)
    {
        low = std::min (low, share);
        high = std::max (high, share);
        sum += share;
    }
    if (high - low > tolerance || low < -tolerance || high > 1.0 + tolerance)
        return std::nullopt;
    return juce::jlimit (0.0, 1.0, sum / 3.0);
}

} // namespace gate1
