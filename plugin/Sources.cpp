#include "Sources.h"

#include "gate1/Settings.h"

#include <algorithm>
#include <cmath>

namespace gate1
{

namespace
{
double inside (double ms, ParameterRange range) { return std::clamp (ms, range.low, range.high); }
} // namespace

juce::StringArray sourceNames() { return { "Drums", "Vocals", "Guitar", "Bass" }; }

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
