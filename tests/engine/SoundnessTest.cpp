// What a host can throw at the Engine that the spec's Tests don't name: NaN and infinite samples, every sample rate a
// host runs at, and settings moving while audio plays.

#include "gate1/Engine.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>
#include <numbers>
#include <vector>

using plugkit::dynamics::DetectionSource;
using plugkit::dynamics::GateMode;

namespace
{

using Channels = std::vector<std::vector<float>>;

Channels sine (int channels, int samples, double amplitude, double frequency, double sampleRate)
{
    Channels out (static_cast<size_t> (channels), std::vector<float> (static_cast<size_t> (samples)));
    for (int ch = 0; ch < channels; ++ch)
        for (int i = 0; i < samples; ++i)
            out[static_cast<size_t> (ch)][static_cast<size_t> (i)] =
                static_cast<float> (amplitude * std::sin (2.0 * std::numbers::pi * frequency * i / sampleRate + ch));
    return out;
}

void play (gate1::Engine& engine, Channels& main, const Channels& sidechain, int block)
{
    const int samples = static_cast<int> (main.front().size());
    for (int start = 0; start < samples; start += block)
    {
        const int n = std::min (block, samples - start);
        std::vector<float*> mainPointers;
        for (auto& channel : main)
            mainPointers.push_back (channel.data() + start);
        std::vector<const float*> sidechainPointers;
        for (const auto& channel : sidechain)
            sidechainPointers.push_back (channel.data() + start);
        const plugkit::ConstAudioBlock key { sidechainPointers.data(), static_cast<int> (sidechain.size()), n };
        engine.process ({ mainPointers.data(), static_cast<int> (main.size()), n }, sidechain.empty() ? nullptr : &key);
    }
}

std::unique_ptr<gate1::Engine> prepared (const gate1::Settings& settings, double sampleRate, int channels = 2)
{
    auto engine = std::make_unique<gate1::Engine>();
    engine->setSettings (settings);
    engine->prepare (sampleRate, 512, channels);
    return engine;
}

bool allFinite (const Channels& audio)
{
    for (const auto& channel : audio)
        for (const float s : channel)
            if (! std::isfinite (s))
                return false;
    return true;
}

float peak (const Channels& audio, int from, int to)
{
    float p = 0.0f;
    for (const auto& channel : audio)
        for (int i = from; i < to; ++i)
            p = std::max (p, std::abs (channel[static_cast<size_t> (i)]));
    return p;
}

} // namespace

TEST_CASE ("A NaN or infinite sample on the track plays as silence, and the Gate plays on as if it never came")
{
    const bool lookahead = GENERATE (false, true);
    const auto mode = GENERATE (GateMode::Gate, GateMode::Duck);
    const gate1::Settings settings { .gateMode = mode, .thresholdDb = -30.0, .rangeDb = 40.0, .lookaheadOn = lookahead };
    constexpr double rate = 48000.0;
    auto clean = prepared (settings, rate);
    auto dirty = prepared (settings, rate);

    Channels a = sine (2, 48000, 0.5, 440.0, rate), b = a;
    b[0][1000] = std::numeric_limits<float>::quiet_NaN();
    b[1][1001] = std::numeric_limits<float>::infinity();
    b[0][1002] = -std::numeric_limits<float>::infinity();
    play (*clean, a, {}, 512);
    play (*dirty, b, {}, 512);

    CHECK (allFinite (b));
    // A second on, the two play the same: nothing of the bad samples stayed in the Gate, its filters or its delay.
    for (size_t ch = 0; ch < 2; ++ch)
        for (size_t i = 24000; i < 48000; ++i)
            REQUIRE (std::abs (a[ch][i] - b[ch][i]) < 1.0e-6f);
    for (int ch = 0; ch < 2; ++ch)
    {
        const auto level = dirty->readOutputLevel (ch);
        CHECK (std::isfinite (level.peakDb));
        CHECK (std::isfinite (level.rmsDb));
    }
}

TEST_CASE ("A NaN or infinite sample on the Sidechain is heard as silence, and the Gate keys on as if it never came")
{
    const gate1::Settings settings { .thresholdDb = -30.0, .rangeDb = 40.0, .detectionSource = DetectionSource::External };
    constexpr double rate = 48000.0;
    auto clean = prepared (settings, rate);
    auto dirty = prepared (settings, rate);

    Channels a = sine (2, 48000, 0.01, 440.0, rate), b = a;
    Channels key = sine (1, 48000, 0.5, 200.0, rate), badKey = key;
    badKey[0][1000] = std::numeric_limits<float>::quiet_NaN();
    badKey[0][2000] = std::numeric_limits<float>::infinity();
    play (*clean, a, key, 512);
    play (*dirty, b, badKey, 512);

    CHECK (allFinite (b));
    for (size_t ch = 0; ch < 2; ++ch)
        for (size_t i = 24000; i < 48000; ++i)
            REQUIRE (std::abs (a[ch][i] - b[ch][i]) < 1.0e-6f);
}

TEST_CASE ("Gate Attack, Hold and Release take the same time at every sample rate a host runs at")
{
    // A loud burst, then quiet: how long the closed Gate takes to reach Range after the burst ends, in ms, should not
    // depend on the rate.
    const gate1::Settings settings { .thresholdDb = -30.0, .rangeDb = 40.0, .attackMs = 1.0, .holdMs = 50.0, .releaseMs = 100.0 };
    double reference = -1.0;
    for (const double rate : { 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 })
    {
        auto engine = prepared (settings, rate);
        const int total = static_cast<int> (rate);
        const int burstEnd = total / 4;
        Channels audio = sine (2, total, 0.5, 1000.0, rate);
        for (auto& channel : audio)
            for (int i = burstEnd; i < total; ++i)
                channel[static_cast<size_t> (i)] *= 0.01f; // -46 dB under the 0.5 burst: under Threshold
        const Channels input = audio;
        play (*engine, audio, {}, 256);

        // When the gain (output over input, in 2 ms windows) first falls within 1 dB of Range.
        const int window = static_cast<int> (0.002 * rate);
        double closedMs = -1.0;
        for (int start = burstEnd; start + window < total; start += window)
        {
            const double g = peak (audio, start, start + window) / peak (input, start, start + window);
            if (20.0 * std::log10 (g) < -39.0)
            {
                closedMs = 1000.0 * (start - burstEnd) / rate;
                break;
            }
        }
        INFO ("rate " << rate << " closed after " << closedMs << " ms");
        REQUIRE (closedMs > 0.0);
        if (reference < 0.0)
            reference = closedMs;
        CHECK (std::abs (closedMs - reference) <= 4.0);
    }
}

TEST_CASE ("Settings moved every block, as host automation does, make no click")
{
    // A steady sine through an open Gate, with Output Gain, Threshold and Range automated: the output never jumps
    // more from one sample to the next than the sine itself can, plus the glide.
    constexpr double rate = 48000.0;
    gate1::Settings settings { .thresholdDb = -60.0, .rangeDb = 40.0 };
    auto engine = prepared (settings, rate);
    Channels audio = sine (2, 96000, 0.25, 100.0, rate);
    const float sineStep = static_cast<float> (0.25 * 2.0 * std::numbers::pi * 100.0 / rate);
    const int block = 64;
    float largestStep = 0.0f;
    float previous[2] = { 0.0f, 0.0f };
    bool first = true;
    for (int start = 0; start < 96000; start += block)
    {
        const int b = start / block;
        settings.outputGainDb = (b % 2 == 0) ? -12.0 : 6.0;          // 18 dB every block
        settings.thresholdDb = (b % 3 == 0) ? -60.0 : -40.0;         // stays under the sine: open
        settings.rangeDb = 20.0 + (b % 5) * 10.0;
        engine->setSettings (settings);
        float* pointers[] = { audio[0].data() + start, audio[1].data() + start };
        engine->process ({ pointers, 2, block }, nullptr);
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < block; ++i)
            {
                const float s = pointers[ch][i];
                if (! first)
                    largestStep = std::max (largestStep, std::abs (s - previous[ch]));
                previous[ch] = s;
            }
        first = false;
    }
    INFO ("largest step " << largestStep << ", the sine's own at +6 dB " << 2.0f * sineStep);
    // Output Gain's glide moves at most a few percent of the level a sample, on top of the sine's own step at +6 dB.
    CHECK (largestStep < 2.0f * sineStep + 0.02f);
}
