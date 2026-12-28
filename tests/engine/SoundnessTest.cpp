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

TEST_CASE ("Gate closing time is stable across sample rates for each style")
{
    // A loud burst, then quiet: how long the closed Gate takes to reach Range after the burst ends, in ms, should not
    // depend on the rate.
    using plugkit::dynamics::GateStyle;
    const auto style = GENERATE (GateStyle::Classic, GateStyle::Clean, GateStyle::Drums, GateStyle::Vocal, GateStyle::Guitar, GateStyle::Bass);
    const gate1::Settings settings { .thresholdDb = -30.0, .rangeDb = 40.0, .attackMs = 1.0, .holdMs = 50.0, .releaseMs = 100.0, .style = style };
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
        settings.output.gainDb = (b % 2 == 0) ? -12.0 : 6.0;          // 18 dB every block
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

namespace
{

// The gain, in dB, of each 2 ms window of out over in, from sample from on.
std::vector<double> windowGainsDb (const Channels& out, const Channels& in, int from, double rate)
{
    const int window = static_cast<int> (0.002 * rate);
    std::vector<double> gains;
    const int total = static_cast<int> (out.front().size());
    for (int start = from; start + window <= total; start += window)
        gains.push_back (20.0 * std::log10 (std::max (peak (out, start, start + window), 1.0e-12f) / peak (in, start, start + window)));
    return gains;
}

// How many times the gain crosses halfway between open and Range: each open or close.
int movesBetween (const std::vector<double>& gainsDb, double rangeDb)
{
    int moves = 0;
    bool open = gainsDb.front() > -rangeDb / 2.0;
    for (const double g : gainsDb)
        if (const bool nowOpen = g > -rangeDb / 2.0; nowOpen != open)
        {
            ++moves;
            open = nowOpen;
        }
    return moves;
}

} // namespace

TEST_CASE ("Gate Hysteresis keeps a level wavering around Gate Threshold from chattering the Gate open and shut")
{
    // A tone opens the Gate, then wavers 2 dB either side of Threshold, ten times a second: with the default 6 dB of
    // Hysteresis the open Gate stays open; with none, it shuts and opens again with every waver.
    constexpr double rate = 48000.0;
    const int total = 2 * static_cast<int> (rate);
    Channels input = sine (2, total, 1.0, 1000.0, rate);
    const double thresholdDb = -30.0;
    for (auto& channel : input)
        for (int i = 0; i < total; ++i)
        {
            const double t = i / rate;
            const double levelDb = t < 0.2 ? -10.0 : thresholdDb + 2.0 * (std::sin (2.0 * std::numbers::pi * 10.0 * t) > 0.0 ? 1.0 : -1.0);
            channel[static_cast<size_t> (i)] *= static_cast<float> (std::pow (10.0, levelDb / 20.0));
        }
    auto chattering = [&] (double hysteresisDb) {
        auto engine = prepared ({ .thresholdDb = thresholdDb, .rangeDb = 40.0, .attackMs = 0.1, .holdMs = 0.0, .releaseMs = 5.0, .hysteresisDb = hysteresisDb }, rate);
        Channels out = input;
        play (*engine, out, {}, 512);
        return movesBetween (windowGainsDb (out, input, static_cast<int> (0.25 * rate), rate), 40.0);
    };
    CHECK (chattering (6.0) == 0);
    CHECK (chattering (0.0) > 10);
}

TEST_CASE ("Gate Hold keeps the Gate open for its time after the level falls, then it starts to close")
{
    constexpr double rate = 48000.0;
    for (const double holdMs : { 0.0, 50.0, 200.0 })
    {
        auto engine = prepared ({ .thresholdDb = -30.0, .rangeDb = 40.0, .attackMs = 0.1, .holdMs = holdMs, .releaseMs = 5.0 }, rate);
        const int total = static_cast<int> (rate);
        const int fall = total / 4;
        Channels input = sine (2, total, 0.5, 1000.0, rate);
        for (auto& channel : input)
            for (int i = fall; i < total; ++i)
                channel[static_cast<size_t> (i)] *= 0.01f;
        Channels out = input;
        play (*engine, out, {}, 256);
        const auto gains = windowGainsDb (out, input, fall, rate);
        // The first window more than 3 dB down: the Gate starting to close.
        const auto closing = std::find_if (gains.begin(), gains.end(), [] (double g) { return g < -3.0; });
        REQUIRE (closing != gains.end());
        const double closingMs = 2.0 * static_cast<double> (closing - gains.begin());
        INFO ("Hold " << holdMs << " ms: starts closing after " << closingMs << " ms");
        // The Gate's level is held 10 ms (plugkit's levelHoldMs, so a waveform's own dips don't read as a fall), then
        // Gate Hold runs.
        constexpr double levelHoldMs = 10.0;
        CHECK (closingMs >= levelHoldMs + holdMs - 2.0);
        CHECK (closingMs <= levelHoldMs + holdMs + 6.0);
    }
}

TEST_CASE ("Bypassed with Gate Lookahead on, the audio still comes out delayed by the latency, and the switch makes no click")
{
    // The host keeps compensating for the latency it was told, so bypass must keep the delay, or the track would jump
    // ahead of the others; and switching in and out fades, closed Gate or not.
    constexpr double rate = 48000.0;
    gate1::Settings settings { .thresholdDb = -20.0, .rangeDb = 40.0, .lookaheadOn = true };
    auto engine = prepared (settings, rate);
    const int latency = engine->latencySamples();
    REQUIRE (latency > 0);
    const int total = static_cast<int> (rate);
    Channels input = sine (2, total, 0.05, 200.0, rate); // -26 dB, under Threshold: the Gate shuts
    Channels out = input;
    const int block = 64;
    float largestStep = 0.0f, previous = 0.0f;
    for (int start = 0; start < total; start += block)
    {
        settings.globalBypass = start >= total / 4 && start < 3 * total / 4;
        engine->setSettings (settings);
        float* pointers[] = { out[0].data() + start, out[1].data() + start };
        engine->process ({ pointers, 2, block }, nullptr);
        for (int i = 0; i < block; ++i)
        {
            if (start + i > latency)
                largestStep = std::max (largestStep, std::abs (pointers[0][i] - previous));
            previous = pointers[0][i];
        }
    }
    // Settled in bypass, the output is the input a latency late, bit for bit.
    for (size_t ch = 0; ch < 2; ++ch)
        for (int i = total / 2; i < 3 * total / 4 - block; ++i)
            REQUIRE (out[ch][static_cast<size_t> (i)] == input[ch][static_cast<size_t> (i - latency)]);
    const float sineStep = static_cast<float> (0.05 * 2.0 * std::numbers::pi * 200.0 / rate);
    INFO ("largest step " << largestStep << ", the sine's own " << sineStep);
    CHECK (largestStep < 2.0f * sineStep);
}

TEST_CASE ("Prepared again at another sample rate, the Engine keeps its timing and latency in milliseconds")
{
    const gate1::Settings settings { .thresholdDb = -30.0, .rangeDb = 40.0, .attackMs = 1.0, .holdMs = 50.0, .releaseMs = 100.0, .lookaheadOn = true };
    gate1::Engine engine;
    engine.setSettings (settings);
    std::vector<double> closedMs;
    for (const double rate : { 48000.0, 96000.0, 44100.0 })
    {
        engine.prepare (rate, 512, 2);
        CHECK (engine.latencySamples() == gate1::latencySamples (true, rate));
        const int total = static_cast<int> (rate);
        const int fall = total / 4;
        Channels input = sine (2, total, 0.5, 1000.0, rate);
        for (auto& channel : input)
            for (int i = fall; i < total; ++i)
                channel[static_cast<size_t> (i)] *= 0.01f;
        Channels out = input;
        play (engine, out, {}, 512);
        // Compare against the input a latency late.
        Channels aligned = input;
        const auto latency = static_cast<size_t> (engine.latencySamples());
        for (auto& channel : aligned)
        {
            std::rotate (channel.rbegin(), channel.rbegin() + static_cast<long> (latency), channel.rend());
            std::fill (channel.begin(), channel.begin() + static_cast<long> (latency), 1.0f);
        }
        const auto gains = windowGainsDb (out, aligned, fall + static_cast<int> (latency), rate);
        const auto shut = std::find_if (gains.begin(), gains.end(), [] (double g) { return g < -39.0; });
        REQUIRE (shut != gains.end());
        closedMs.push_back (2.0 * static_cast<double> (shut - gains.begin()));
    }
    INFO ("closed after " << closedMs[0] << ", " << closedMs[1] << ", " << closedMs[2] << " ms");
    CHECK (std::abs (closedMs[1] - closedMs[0]) <= 4.0);
    CHECK (std::abs (closedMs[2] - closedMs[0]) <= 4.0);
}
