#pragma once

#include "PluginProcessor.h"
#include "plugkit/ui/EditHistory.h"

namespace gate1
{
// A single host parameter is the whole transaction. Never keep the editor,
// waveform or controls in the history. A new host write owns the value even
// when it reasserts the same number during an end-gesture callback.
struct OpeningEdit
{
    PluginProcessor& processor;
    juce::RangedAudioParameter& threshold;
    float before, after;
    unsigned generation;
    int revision;

    bool operator() (plugkit::ui::EditHistory::Direction direction) const
    {
        using Direction = plugkit::ui::EditHistory::Direction;
        auto& observation = processor.observation;
        const bool initial = direction == Direction::initial;
        const auto expected = initial ? generation : observation.epoch.load();
        const auto slot = initial ? revision : processor.session().compareRevision();
        const float from = direction == Direction::undo ? after : before;
        const float to = direction == Direction::undo ? before : after;
        const auto ready = [&] (unsigned epoch)
        {
            return observation.epoch.load() == epoch && processor.session().compareRevision() == slot
                && juce::exactlyEqual (threshold.getValue(), from)
                && (! initial || (observation.sealed.load() == generation && observation.request.load() == generation
                    && processor.getSampleRate() == 48000 && processor.getMainBusNumInputChannels() == 1
                    && ! processor.isNonRealtime() && Observation::supported (processor.heldSettings())));
        };
        if (! juce::MessageManager::existsAndIsCurrentThread() || ! ready (expected))
            return false;

        const auto writes = observation.thresholdWrites.load();
        threshold.beginChangeGesture();
        // Our own gesture advances the epoch once. A reentrant host edit
        // during gesture begin must win before we send any value.
        const bool write = ready (expected + 1);
        if (write) threshold.setValueNotifyingHost (to);
        threshold.endChangeGesture();
        return write && processor.session().compareRevision() == slot
            && observation.thresholdWrites.load() == writes + 1
            && juce::exactlyEqual (threshold.getValue(), to);
    }
};
}
