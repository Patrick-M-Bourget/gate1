#include "gate1/Engine.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <limits>
#include <random>
#include <utility>
#include <vector>

using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;

namespace
{

// Plays blocks of a constant 1.0 through engine and returns the last sample of the last block.
float playOnes (gate1::Engine& engine, int blocks, int blockSize = 512)
{
    std::vector<float> left, right;
    for (int block = 0; block < blocks; ++block)
    {
        left.assign (static_cast<size_t> (blockSize), 1.0f);
        right.assign (static_cast<size_t> (blockSize), 1.0f);
        float* channels[] = { left.data(), right.data() };
        engine.process ({ channels, 2, blockSize }, nullptr);
    }
    return left.back();
}

} // namespace

TEST_CASE ("Output Gain starts at its level and settles at each new level")
{
    gate1::Engine engine;
    engine.setSettings ({ .output = { .gainDb = -6.0 } });
    engine.prepare (48000.0, 512, 2);
    CHECK_THAT (playOnes (engine, 1), WithinRel (std::pow (10.0f, -6.0f / 20.0f), 1.0e-5f));

    engine.setSettings ({ .output = { .gainDb = 12.0 } });
    // plugkit's glide time constant is 7 ms: 100 blocks of 512 at 48 kHz is over a second.
    CHECK_THAT (playOnes (engine, 100), WithinRel (std::pow (10.0f, 12.0f / 20.0f), 1.0e-5f));
}

TEST_CASE ("Output Gain glides to a new level, with no jump")
{
    gate1::Engine engine;
    engine.prepare (48000.0, 512, 1);
    engine.setSettings ({ .output = { .gainDb = 24.0 } });
    std::vector<float> samples (512, 1.0f);
    float* channels[] = { samples.data() };
    engine.process ({ channels, 1, 512 }, nullptr);
    CHECK (samples.front() < 1.1f);
    for (size_t i = 1; i < samples.size(); ++i)
        CHECK (samples[i] >= samples[i - 1]);
}

TEST_CASE ("Global Bypass plays the input at unity, whatever Output Gain is")
{
    gate1::Engine engine;
    engine.setSettings ({ .output = { .gainDb = -24.0 }, .globalBypass = true });
    engine.prepare (48000.0, 512, 2);
    CHECK_THAT (playOnes (engine, 1), WithinAbs (1.0f, 1.0e-6f));
}

TEST_CASE ("Output Gain reaches +36 dB at the top of eq1's range and silence at its bottom")
{
    gate1::Engine engine;
    engine.setSettings ({ .output = { .gainDb = 36.0 } });
    engine.prepare (48000.0, 512, 2);
    CHECK_THAT (playOnes (engine, 1), WithinRel (std::pow (10.0f, 36.0f / 20.0f), 1.0e-5f));
    engine.setSettings ({ .output = { .gainDb = -std::numeric_limits<double>::infinity() } });
    CHECK_THAT (playOnes (engine, 100), WithinAbs (0.0f, 1.0e-6f));
}

TEST_CASE ("Phase Invert flips the output, and Output Pan hard left silences the right")
{
    gate1::Engine engine;
    engine.setSettings ({ .output = { .phaseInvert = true } });
    engine.prepare (48000.0, 512, 2);
    CHECK_THAT (playOnes (engine, 1), WithinAbs (-1.0f, 1.0e-6f));

    engine.setSettings ({ .output = { .pan = -1.0 } });
    std::vector<float> left, right;
    for (int block = 0; block < 100; ++block)
    {
        left.assign (512, 1.0f);
        right.assign (512, 1.0f);
        float* channels[] = { left.data(), right.data() };
        engine.process ({ channels, 2, 512 }, nullptr);
    }
    CHECK_THAT (left.back(), WithinAbs (1.0f, 1.0e-5f));
    CHECK_THAT (right.back(), WithinAbs (0.0f, 1.0e-5f));
}

namespace
{
// Plays seconds of steady white noise at 0.25 peak through engine; returns the output's and the input's mean square
// over the last second.
std::pair<double, double> playNoise (gate1::Engine& engine, double seconds)
{
    std::mt19937 random (7);
    std::uniform_real_distribution<float> noise (-0.25f, 0.25f);
    const int blocks = static_cast<int> (seconds * 48000.0 / 512.0);
    const int lastSecond = blocks - static_cast<int> (48000.0 / 512.0);
    double out = 0.0, in = 0.0;
    std::vector<float> left (512), right (512);
    for (int block = 0; block < blocks; ++block)
    {
        for (size_t i = 0; i < 512; ++i)
        {
            left[i] = noise (random);
            right[i] = noise (random);
            if (block >= lastSecond)
                in += 0.5 * static_cast<double> (left[i] * left[i] + right[i] * right[i]);
        }
        float* channels[] = { left.data(), right.data() };
        engine.process ({ channels, 2, 512 }, nullptr);
        if (block >= lastSecond)
            for (size_t i = 0; i < 512; ++i)
                out += 0.5 * static_cast<double> (left[i] * left[i] + right[i] * right[i]);
    }
    return { out, in };
}
} // namespace

TEST_CASE ("Auto Gain is off by default, brings a gated signal back to the input's loudness, and holds off under Global Bypass")
{
    CHECK_FALSE (gate1::Settings {}.autoGain);
    // Noise always under a 0 dB Threshold, closed 6 dB down: with Auto Gain on, back within 1 dB of the input.
    const gate1::Settings closed { .thresholdDb = 0.0, .rangeDb = 6.0, .autoGain = true };
    gate1::Engine engine;
    engine.setSettings (closed);
    engine.prepare (48000.0, 512, 2);
    const auto [out, in] = playNoise (engine, 12.0);
    CHECK (std::abs (10.0 * std::log10 (out / in)) < 1.0);
    CHECK_THAT (engine.autoGainDb(), WithinAbs (6.0, 1.0));

    // Without it, the gaps play 6 dB down.
    auto plainSettings = closed;
    plainSettings.autoGain = false;
    gate1::Engine plain;
    plain.setSettings (plainSettings);
    plain.prepare (48000.0, 512, 2);
    const auto [plainOut, plainIn] = playNoise (plain, 4.0);
    CHECK_THAT (10.0 * std::log10 (plainOut / plainIn), WithinAbs (-6.0, 0.5));

    // Under Global Bypass it measures nothing, and the input plays at unity.
    auto bypassedSettings = closed;
    bypassedSettings.globalBypass = true;
    gate1::Engine bypassed;
    bypassed.setSettings (bypassedSettings);
    bypassed.prepare (48000.0, 512, 2);
    CHECK_THAT (playOnes (bypassed, 20), WithinAbs (1.0f, 1.0e-6f));
    CHECK (bypassed.autoGainDb() == 0.0);
}

TEST_CASE ("At zero Mix the trimmed stereo input follows lookahead, bypass restores both channels")
{
    for (bool bypass : { false, true })
    {
        gate1::Settings s;
        s.lookaheadOn = true;
        s.globalBypass = bypass;
        s.inputPan = 1;
        s.inputGainDb = -6;
        s.mix = 0;
        gate1::Engine engine;
        engine.setSettings (s);
        engine.prepare (48000, 1024, 2);
        std::vector<float> a (1024), b (1024);
        a[0] = b[0] = 1;
        float* data[] { a.data(), b.data() };
        engine.process ({ data, 2, 1024 }, nullptr);
        const auto delay = static_cast<std::size_t> (gate1::latencySamples (true, 48000));
        REQUIRE (delay < a.size());
        CHECK (a[delay] == (bypass ? 1.f : 0.f));
        CHECK_THAT (b[delay], WithinAbs (bypass ? 1 : std::pow (10., -0.3), 1.e-6));
    }
}
