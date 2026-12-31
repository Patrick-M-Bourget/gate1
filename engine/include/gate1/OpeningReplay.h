#pragma once

#include "gate1/Engine.h"
#include "gate1/MarkedOpening.h"
#include "gate1/Guard.h"

namespace gate1
{
// Offline only. Mark coordinates refer to this mono 48 kHz, internal-key,
// zero-lookahead replay. No live Engine, editor or parameter state is used.
// The caller must supply representative wanted and background intervals.
inline std::optional<Opening> replayOpening (std::span<const float> mono48k,
                                             std::span<const plugkit::learn::Mark> wanted,
                                             std::span<const plugkit::learn::Mark> bed)
{
    const auto observation = plugkit::learn::measure (mono48k, 48000, 6);
    if (observation.quality != plugkit::learn::Quality::measured
        || observation.anchor < -50 || observation.aboveMinus60 < 20
        || wanted.empty() || bed.empty())
        return {};

    Engine replay;
    Settings profile;
    profile.thresholdDb = -40;
    profile.style = plugkit::dynamics::GateStyle::Clean;
    profile.attackMs = 3;
    profile.holdMs = 15;
    profile.releaseMs = 120;
    profile.rangeDb = 18;
    profile.ratio = 2;
    profile.kneeDb = 6;
    replay.prepare (48000, 256, 1);
    replay.setSettings (profile);
    plugkit::learn::Capture trace (mono48k.size());
    for (float sample : mono48k)
    {
        auto* channel = &sample;
        replay.process ({ &channel, 1, 1 }, nullptr);
        const auto held = static_cast<float> (std::clamp (replay.heldDetectorDb(), -150.0, 0.0));
        if (! trace.push ({ &held, 1 })) return {};
    }
    std::vector<float> fresh;
    for(float a:mono48k) fresh.push_back(std::clamp(20.f*std::log10(std::max(1e-8f,std::abs(a))),-150.f,0.f));
    for(auto list:{wanted,bed})for(auto m:list)
        if(!isolated(trace.view(),fresh,m.first,m.end))return {};
    return markedOpening (trace.view(), wanted, bed);
}
} // namespace gate1
