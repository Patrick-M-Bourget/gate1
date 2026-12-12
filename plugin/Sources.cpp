#include "Sources.h"

#include "gate1/Settings.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace gate1
{

namespace
{
constexpr double inf = std::numeric_limits<double>::infinity();

// Each path runs through its Factory Presets (presets/factory), at the Character each Preset saves:
// Drums: Kick at 0.3, Snare at 0.5 (a new gate1 starts there), Toms at 0.72.
// Vocals: Expander at 0.4, Spoken Voice at 0.55, Duck Under Voice at 0.8.
// Guitar: High Gain at 0.25, Noise at 0.55. Bass: Noise at 0.5.
// The ends reach past the Presets either way: Tight snappier than any, Natural smoother.
// Vocals expand gently with a soft knee and a key High-Pass under the voice; Guitar and Bass close fully with more
// Hysteresis, against the chatter of a decaying note, Guitar's key High-Pass under the guitar and Bass's key Low-Pass
// over it (the factory noise gates' choices).
const std::array<SourceSettings, sourceCount> all { {
    { { { { 0.0, { 0.02, 15.0, 40.0 } },
          { 0.3, { 0.05, 30.0, 80.0 } },
          { 0.5, { 0.05, 40.0, 150.0 } },
          { 0.72, { 0.1, 80.0, 300.0 } },
          { 1.0, { 0.5, 200.0, 800.0 } } } },
      5, inf, 0.0, 6.0, false, 100.0, false, 10000.0 },
    { { { { 0.0, { 0.5, 20.0, 100.0 } },
          { 0.4, { 2.0, 50.0, 250.0 } },
          { 0.55, { 2.0, 80.0, 300.0 } },
          { 0.8, { 10.0, 200.0, 500.0 } },
          { 1.0, { 20.0, 400.0, 1200.0 } } } },
      5, 2.0, 6.0, 6.0, true, 100.0, false, 10000.0 },
    { { { { 0.0, { 0.05, 5.0, 20.0 } },
          { 0.25, { 0.1, 10.0, 40.0 } },
          { 0.55, { 0.5, 40.0, 150.0 } },
          { 1.0, { 2.0, 150.0, 500.0 } } } },
      4, inf, 0.0, 8.0, true, 80.0, false, 10000.0 },
    { { { { 0.0, { 0.2, 15.0, 60.0 } },
          { 0.5, { 1.0, 60.0, 250.0 } },
          { 1.0, { 4.0, 200.0, 800.0 } } } },
      3, inf, 0.0, 8.0, false, 100.0, true, 1500.0 },
} };

double between (double from, double to, double share) { return from * std::pow (to / from, share); }

double inside (double ms, ParameterRange range) { return std::clamp (ms, range.low, range.high); }
} // namespace

juce::StringArray sourceNames() { return { "Drums", "Vocals", "Guitar", "Bass" }; }

const SourceSettings& settingsOf (Source source) { return all[static_cast<size_t> (source)]; }

Timing timingAt (Source source, double character)
{
    const auto& s = settingsOf (source);
    const double c = std::clamp (character, 0.0, 1.0);
    int upper = 1;
    while (upper < s.knotCount - 1 && s.knots[static_cast<size_t> (upper)].character < c)
        ++upper;
    const auto& a = s.knots[static_cast<size_t> (upper - 1)];
    const auto& b = s.knots[static_cast<size_t> (upper)];
    const double share = std::clamp ((c - a.character) / (b.character - a.character), 0.0, 1.0);
    return { between (a.timing.attackMs, b.timing.attackMs, share), between (a.timing.holdMs, b.timing.holdMs, share),
             between (a.timing.releaseMs, b.timing.releaseMs, share) };
}

Timing trimmed (Timing timing, Trims trims)
{
    namespace ranges = parameterRanges;
    const auto by = [] (double trim) { return std::pow (trimBase, std::clamp (trim, trimLow, trimHigh)); };
    return { inside (timing.attackMs * by (trims.attack), ranges::attack), inside (timing.holdMs * by (trims.hold), ranges::hold),
             inside (timing.releaseMs * by (trims.release), ranges::release) };
}

double trimFor (double baseMs, double wantedMs)
{
    if (baseMs <= 0.0 || wantedMs <= 0.0)
        return wantedMs > baseMs ? trimHigh : trimLow;
    return std::clamp (std::log (wantedMs / baseMs) / std::log (trimBase), trimLow, trimHigh);
}

} // namespace gate1
