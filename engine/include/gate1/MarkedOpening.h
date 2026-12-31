#pragma once

#include <plugkit/LearnLevels.h>

namespace gate1
{
// Caller supplies the GateStage held detector trace and explicit nonoverlapping
// marks on that timeline. Whole-input clipping/readiness is checked upstream.
// This result describes opening only. No parameter writes or closing estimate.
struct Opening
{
    double thresholdDb, separationDb;
};
inline std::optional<Opening> markedOpening (std::span<const float> heldDb,
                                             std::span<const plugkit::learn::Mark> wanted,
                                             std::span<const plugkit::learn::Mark> bed)
{
    if (wanted.empty() || bed.empty()) return {};
    double weakest = 0, loudestBed = -150;
    for (auto w : wanted)
    {
        auto peak = plugkit::learn::markedPeakDb (heldDb, w);
        if (! peak || *peak > 0) return {};
        weakest = std::min (weakest, *peak);
        for (auto q : bed)
            if (w.first < q.end && q.first < w.end) return {};
    }
    for (auto q : bed)
    {
        auto peak = plugkit::learn::markedPeakDb (heldDb, q);
        if (! peak) return {};
        loudestBed = std::max (loudestBed, *peak);
    }
    const double threshold = (weakest + loudestBed + 6.0) / 2.0;
    if (loudestBed <= -100 || weakest - loudestBed < 12 || threshold < -80 || threshold > 0)
        return {};
    return Opening { threshold, weakest - loudestBed };
}
} // namespace gate1
