// The Engine's level taps: the level history (a LevelRecord a run) the Level and Gain Reduction Graph and the Gain
// Reduction meter read, and the Output Level the Output Meter reads.

#include "gate1/Engine.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <memory>
#include <numbers>
#include <vector>

using Catch::Matchers::WithinAbs;

namespace
{

constexpr double sampleRate = 48000.0;

using Channels = std::vector<std::vector<float>>;

Channels sine (int channels, int samples, double amplitude)
{
    Channels out (static_cast<size_t> (channels), std::vector<float> (static_cast<size_t> (samples)));
    for (int ch = 0; ch < channels; ++ch)
        for (int i = 0; i < samples; ++i)
            out[static_cast<size_t> (ch)][static_cast<size_t> (i)] =
                static_cast<float> (amplitude * std::sin (2.0 * std::numbers::pi * 1000.0 * i / sampleRate + ch));
    return out;
}

void play (gate1::Engine& engine, Channels& main, int block)
{
    const int samples = static_cast<int> (main.front().size());
    for (int start = 0; start < samples; start += block)
    {
        const int n = std::min (block, samples - start);
        std::vector<float*> pointers;
        for (auto& channel : main)
            pointers.push_back (channel.data() + start);
        engine.process ({ pointers.data(), static_cast<int> (main.size()), n }, nullptr);
    }
}

// An Engine is not movable (its taps hold atomics), so it is handed over held.
std::unique_ptr<gate1::Engine> prepared (const gate1::Settings& settings, int channels = 2)
{
    auto engine = std::make_unique<gate1::Engine>();
    engine->setSettings (settings);
    engine->prepare (sampleRate, 512, channels);
    return engine;
}

std::vector<gate1::LevelRecord> readAll (gate1::Engine& engine)
{
    std::vector<gate1::LevelRecord> records (static_cast<size_t> (engine.levelHistoryCapacity()));
    records.resize (static_cast<size_t> (engine.readLevels (records.data(), static_cast<int> (records.size()))));
    return records;
}

} // namespace

TEST_CASE ("The level history holds one record a 16-sample run, whatever the block size", "[levels]")
{
    for (const int block : { 512, 37, 16, 1 })
    {
        auto engineHeld = prepared ({});
        auto& engine = *engineHeld;
        auto audio = sine (2, 1600, 0.5);
        play (engine, audio, block);
        const auto records = readAll (engine);
        REQUIRE (records.size() == 100);
        // Open (a -6 dB sine over a -40 dB Gate Threshold), the Input and Output Level read the sine's peak and the
        // Gate lowers nothing.
        for (size_t i = 2; i < records.size(); ++i)
        {
            REQUIRE_THAT (records[i].inputDb, WithinAbs (-6.02, 0.1));
            REQUIRE_THAT (records[i].outputDb, WithinAbs (records[i].inputDb, 1e-9));
            REQUIRE (records[i].gainReductionDb == 0.0);
        }
        REQUIRE (readAll (engine).empty());
    }
}

TEST_CASE ("A closed Gate's record holds its Gain Reduction and the Output Level under it", "[levels]")
{
    auto engineHeld = prepared ({ .thresholdDb = -20.0, .rangeDb = 60.0, .releaseMs = 5.0 });
    auto& engine = *engineHeld;
    auto audio = sine (2, 48000, 0.01); // -40 dB, under Gate Threshold
    play (engine, audio, 480);
    const auto records = readAll (engine);
    REQUIRE (! records.empty());
    const auto& last = records.back();
    REQUIRE_THAT (last.gainReductionDb, WithinAbs (60.0, 0.01));
    REQUIRE_THAT (last.inputDb, WithinAbs (-40.0, 0.1));
    REQUIRE_THAT (last.outputDb, WithinAbs (-100.0, 0.1));
}

TEST_CASE ("Silence reads the level floor", "[levels]")
{
    auto engineHeld = prepared ({});
    auto& engine = *engineHeld;
    Channels silence (2, std::vector<float> (4800, 0.0f));
    play (engine, silence, 480);
    const auto records = readAll (engine);
    REQUIRE (records.size() == 300);
    for (const auto& record : records)
    {
        REQUIRE (record.inputDb == plugkit::levelFloorDb);
        REQUIRE (record.outputDb == plugkit::levelFloorDb);
    }
}

TEST_CASE ("Under Global Bypass the Gain Reduction the Gate would apply still shows, while the input plays", "[levels]")
{
    // As the closed Gate above, under Global Bypass: its Gain Reduction still reaches Gate Range, while the output reads
    // as the input does.
    auto engineHeld = prepared ({ .thresholdDb = -20.0, .rangeDb = 60.0, .releaseMs = 5.0, .globalBypass = true });
    auto& engine = *engineHeld;
    auto audio = sine (2, 48000, 0.01); // -40 dB, under Gate Threshold
    play (engine, audio, 480);
    const auto records = readAll (engine);
    REQUIRE (! records.empty());
    const auto& last = records.back();
    CHECK_THAT (last.gainReductionDb, WithinAbs (60.0, 0.01));
    CHECK_THAT (last.inputDb, WithinAbs (-40.0, 0.1));
    CHECK_THAT (last.outputDb, WithinAbs (last.inputDb, 0.1));
}

TEST_CASE ("skipLevels drops what the history holds", "[levels]")
{
    auto engineHeld = prepared ({});
    auto& engine = *engineHeld;
    auto audio = sine (1, 320, 0.5);
    play (engine, audio, 64);
    engine.skipLevels();
    REQUIRE (readAll (engine).empty());
    auto more = sine (1, 32, 0.5);
    play (engine, more, 32);
    REQUIRE (readAll (engine).size() == 2);
}

TEST_CASE ("The Output Level reads each main channel after Output Gain", "[levels]")
{
    auto engineHeld = prepared ({ .output = { .gainDb = -6.0 } });
    auto& engine = *engineHeld;
    auto audio = sine (2, 48000, 0.5);
    play (engine, audio, 480);
    for (int ch = 0; ch < 2; ++ch)
    {
        const auto level = engine.readOutputLevel (ch);
        REQUIRE_THAT (level.peakDb, WithinAbs (-12.04, 0.05));
        REQUIRE_THAT (level.rmsDb, WithinAbs (-15.05, 0.05));
        // The read takes the peak.
        REQUIRE (engine.readOutputLevel (ch).peakDb == plugkit::levelFloorDb);
    }
    REQUIRE (engine.readOutputLevel (2).peakDb == plugkit::levelFloorDb);
}

TEST_CASE ("The level history keeps a peak at every position, even across split runs", "[levels]")
{
    constexpr int samples = plugkit::runSamples;
    for (int block : { 1, 7, samples })
    {
        auto engine = prepared ({ .globalBypass = true });
        Channels audio (2, std::vector<float> (samples * samples, 0.125f));
        for (int i = 0; i < samples; ++i)
            audio[static_cast<size_t> (i % 2)][static_cast<size_t> (i * samples + i)] = -0.5f;
        play (*engine, audio, block);
        const auto records = readAll (*engine);
        REQUIRE (records.size() == samples);
        for (const auto& record : records)
        {
            CHECK_THAT (record.inputDb, WithinAbs (20.0 * std::log10 (0.5), 1e-9));
            CHECK_THAT (record.outputDb, WithinAbs (record.inputDb, 1e-9));
        }
    }
}
