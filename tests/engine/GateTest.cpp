// The Gate as gate1 plays it: plugkit's GateStage with gate1's Sidechain, Gate Mode, Lookahead and Key Listen, checked
// through the Engine as the Plugin Shell drives it (the spec's Tests section).

#include "gate1/Engine.h"
#include <plugkit/test/Signals.h>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <cmath>
#include <memory>
#include <numbers>
#include <vector>

using Catch::Matchers::WithinRel;
using plugkit::dynamics::DetectionSource;
using plugkit::dynamics::GateMode;

namespace
{

constexpr double sampleRate = 48000.0;
constexpr int blockSize = 480;

using Channels = std::vector<std::vector<float>>;

Channels constant (int channels, int samples, float value)
{
    return Channels (static_cast<size_t> (channels), std::vector<float> (static_cast<size_t> (samples), value));
}

// A sine of amplitude at frequency, with a different phase on each channel.
Channels sine (int channels, int samples, double amplitude, double frequency = 1000.0)
{
    Channels out = constant (channels, samples, 0.0f);
    for (int ch = 0; ch < channels; ++ch)
        for (int i = 0; i < samples; ++i)
            out[static_cast<size_t> (ch)][static_cast<size_t> (i)] =
                static_cast<float> (amplitude * std::sin (2.0 * std::numbers::pi * frequency * i / sampleRate + ch));
    return out;
}

// Plays main (in place) through engine in blocks, with sidechain as the Sidechain, or none if it holds no channels.
void play (gate1::Engine& engine, Channels& main, const Channels& sidechain = {}, int block = blockSize)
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

// An Engine is not movable (its taps hold atomics), so it is handed over held.
std::unique_ptr<gate1::Engine> prepared (const gate1::Settings& settings, int channels = 2)
{
    auto engine = std::make_unique<gate1::Engine>();
    engine->setSettings (settings);
    engine->prepare (sampleRate, blockSize, channels);
    return engine;
}

// One second.
constexpr int second = static_cast<int> (sampleRate);

} // namespace

TEST_CASE ("Open, the Gate passes the audio bit for bit")
{
    auto engineHeld = prepared ({});
    auto& engine = *engineHeld;
    const auto input = sine (2, second, 0.5);
    auto output = input;
    play (engine, output);
    CHECK (output == input);
}

TEST_CASE ("Settled off by Global Bypass, a quiet input passes bit for bit")
{
    auto engineHeld = prepared ({ .globalBypass = true });
    auto& engine = *engineHeld;
    const auto input = sine (2, second, 0.001);
    auto output = input;
    play (engine, output);
    CHECK (output == input);
}

TEST_CASE ("Closed, the hard gate lowers a quiet input by Gate Range")
{
    // -60 dB under a -40 dB Gate Threshold: closed once Gate Hold and Gate Release have run out.
    auto engineHeld = prepared ({ .rangeDb = 40.0 });
    auto& engine = *engineHeld;
    auto output = constant (2, second, 0.001f);
    play (engine, output);
    CHECK_THAT (output[0].back(), WithinRel (0.001f * 0.01f, 1.0e-3f));
    CHECK_THAT (output[1].back(), WithinRel (0.001f * 0.01f, 1.0e-3f));
}

TEST_CASE ("Gate Ratio makes it an expander: 2:1 takes off a dB for each dB under Gate Threshold")
{
    // 20 dB under: 20 dB off at 2:1, well inside a 90 dB Gate Range.
    auto engineHeld = prepared ({ .rangeDb = 90.0, .ratio = 2.0 });
    auto& engine = *engineHeld;
    auto output = constant (2, second, 0.001f);
    play (engine, output);
    CHECK_THAT (output[0].back(), WithinRel (0.001f * 0.1f, 1.0e-3f));
}

TEST_CASE ("Duck lowers the audio by Gate Range while the key is loud")
{
    auto engineHeld = prepared ({ .gateMode = GateMode::Duck, .rangeDb = 10.0 });
    auto& engine = *engineHeld;
    auto output = constant (2, second, 0.5f);
    play (engine, output);
    CHECK_THAT (output[0].back(), WithinRel (0.5f * static_cast<float> (std::pow (10.0, -0.5)), 1.0e-3f));
}

TEST_CASE ("In Duck with no key, the audio passes bit for bit")
{
    SECTION ("a quiet key")
    {
        auto engineHeld = prepared ({ .gateMode = GateMode::Duck });
        auto& engine = *engineHeld;
        const auto input = sine (2, second, 0.001);
        auto output = input;
        play (engine, output);
        CHECK (output == input);
    }
    SECTION ("External, with no Sidechain connected")
    {
        auto engineHeld = prepared ({ .gateMode = GateMode::Duck, .detectionSource = DetectionSource::External });
        auto& engine = *engineHeld;
        const auto input = sine (2, second, 0.5);
        auto output = input;
        play (engine, output);
        CHECK (output == input);
    }
}

TEST_CASE ("External with no Sidechain connected, the Gate stays open")
{
    auto engineHeld = prepared ({ .detectionSource = DetectionSource::External });
    auto& engine = *engineHeld;
    const auto input = sine (2, second, 0.001);
    auto output = input;
    play (engine, output);
    CHECK (output == input);
}

TEST_CASE ("A loud Sidechain keeps the Gate open on a quiet track, whatever its channels")
{
    const gate1::Settings external { .detectionSource = DetectionSource::External };
    SECTION ("a mono Sidechain under a stereo track")
    {
        auto engineHeld = prepared (external, 2);
        auto& engine = *engineHeld;
        const auto input = sine (2, second, 0.001);
        auto output = input;
        play (engine, output, sine (1, second, 0.5, 100.0));
        CHECK (output == input);
    }
    SECTION ("a stereo Sidechain under a mono track")
    {
        auto engineHeld = prepared (external, 1);
        auto& engine = *engineHeld;
        const auto input = sine (1, second, 0.001);
        auto output = input;
        play (engine, output, sine (2, second, 0.5, 100.0));
        CHECK (output == input);
    }
    SECTION ("and a quiet one closes it")
    {
        auto engineHeld = prepared (external, 2);
        auto& engine = *engineHeld;
        auto output = constant (2, second, 0.5f);
        play (engine, output, sine (1, second, 0.0001));
        CHECK_THAT (output[0].back(), WithinRel (0.5f * 0.01f, 1.0e-3f));
    }
}

TEST_CASE ("The latency is none with Gate Lookahead off and the 10 ms budget with it on")
{
    for (const double rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        gate1::Engine engine;
        engine.prepare (rate, blockSize, 2);
        CHECK (engine.latencySamples() == 0);
        CHECK (gate1::latencySamples (false, rate) == 0);
        engine.setSettings ({ .lookaheadOn = true });
        CHECK (engine.latencySamples() == gate1::latencySamples (true, rate));
        CHECK (gate1::latencySamples (true, rate) == static_cast<int> (std::lround (rate / 100.0)));
    }
}

TEST_CASE ("With Gate Lookahead on, the open Gate delays the audio by the budget, bit for bit")
{
    auto engineHeld = prepared ({ .lookaheadOn = true });
    auto& engine = *engineHeld;
    const auto input = sine (2, second, 0.5);
    auto output = input;
    play (engine, output);
    const auto delay = static_cast<size_t> (gate1::latencySamples (true, sampleRate));
    for (size_t ch = 0; ch < 2; ++ch)
        CHECK (std::equal (input[ch].begin(), input[ch].end() - static_cast<long> (delay), output[ch].begin() + static_cast<long> (delay)));
}

TEST_CASE ("Gate Lookahead lets the Gate open before a hit, so its first edge comes through")
{
    // A second of silence closes the Gate, then a hit at half scale. Gate Attack, at 0.1 ms, opens it well within the
    // 2 ms Gate Lookahead.
    const auto hitOutput = [] (bool lookahead) {
        auto engineHeld = prepared ({ .attackMs = 0.1, .lookaheadOn = lookahead, .lookaheadMs = 2.0 });
        auto& engine = *engineHeld;
        auto audio = constant (2, 2 * second, 0.0f);
        for (auto& channel : audio)
            std::fill (channel.begin() + second, channel.end(), 0.5f);
        play (engine, audio);
        return audio[0][static_cast<size_t> (second + engine.latencySamples())];
    };
    CHECK (hitOutput (false) < 0.05f);
    CHECK (hitOutput (true) > 0.45f);
}

TEST_CASE ("Switching Gate Lookahead makes no click")
{
    // A 100 Hz sine, open, with Gate Lookahead switched on part-way and off again: no sample jumps further than the
    // sine itself moves in a sample, with room for the crossfade between its delayed and undelayed copies.
    auto engineHeld = prepared ({});
    auto& engine = *engineHeld;
    auto audio = sine (1, 3 * second, 0.5, 100.0);
    std::vector<float*> pointers { audio[0].data() };
    for (int start = 0, block = 0; start < 3 * second; start += blockSize, ++block)
    {
        engine.setSettings ({ .lookaheadOn = start >= second && start < 2 * second });
        engine.process ({ pointers.data(), 1, blockSize }, nullptr);
        pointers[0] += blockSize;
    }
    const double sineStep = 0.5 * 2.0 * std::numbers::pi * 100.0 / sampleRate;
    double largest = 0.0;
    for (size_t i = 1; i < audio[0].size(); ++i)
        largest = std::max (largest, static_cast<double> (std::abs (audio[0][i] - audio[0][i - 1])));
    CHECK (largest < 2.0 * sineStep);
}

TEST_CASE ("Key Listen plays the key in place of the audio, and lets go bit for bit")
{
    const auto key = sine (1, second, 0.25, 300.0);
    auto engineHeld = prepared ({ .detectionSource = DetectionSource::External, .keyListen = true });
    auto& engine = *engineHeld;
    auto output = sine (2, second, 0.5);
    play (engine, output, key);
    // A mono key plays on both channels.
    CHECK (output[0].back() == key[0].back());
    CHECK (output[1].back() == key[0].back());

    engine.setSettings ({ .detectionSource = DetectionSource::External });
    play (engine, output, key); // let go, and settled
    const auto input = sine (2, second, 0.5);
    output = input;
    play (engine, output, key);
    CHECK (output == input);
}

TEST_CASE ("Mix, Bypass and Key Listen retain the input from before the switch under Lookahead")
{
    for (int reference = 0; reference < 3; ++reference)
    {
        CAPTURE (reference);
        gate1::Settings settings { .thresholdDb = -3.0, .rangeDb = 90.0, .releaseMs = 5.0, .lookaheadOn = true };
        auto engine = prepared (settings);
        auto quiet = constant (2, second, 0.001f);
        play (*engine, quiet);
        REQUIRE (std::abs (quiet.front().back()) < 0.000001f);

        // Start a fade with silence at the input. For the first 256 samples
        // every reference should still be reading the earlier quiet signal.
        settings.mix = reference == 0 ? 0.0 : 1.0;
        settings.globalBypass = reference == 1;
        settings.keyListen = reference == 2;
        engine->setSettings (settings);
        auto silence = constant (2, 256, 0.0f);
        play (*engine, silence);
        for (const auto& channel : silence)
            CHECK (channel.back() > 0.0001f);
    }
}

TEST_CASE ("The key filters shape what the Gate hears, and leave the audio alone")
{
    // A loud 50 Hz key keeps a quiet track open; with the Key High-Pass at 1 kHz the Gate barely hears it and closes.
    const auto key = sine (1, second, 0.1, 50.0);
    SECTION ("unfiltered, open")
    {
        auto engineHeld = prepared ({ .detectionSource = DetectionSource::External });
        auto& engine = *engineHeld;
        const auto input = sine (2, second, 0.001);
        auto output = input;
        play (engine, output, key);
        CHECK (output == input);
    }
    SECTION ("high-passed, closed")
    {
        auto engineHeld = prepared ({ .detectionSource = DetectionSource::External, .keyHighPassOn = true, .keyHighPassHz = 1000.0 });
        auto& engine = *engineHeld;
        auto output = constant (2, second, 0.001f);
        play (engine, output, key);
        CHECK_THAT (output[0].back(), WithinRel (0.001f * 0.01f, 1.0e-3f));
    }
}

TEST_CASE ("Key Filter Slope steepens both key filters: two octaves out, 12 dB/oct takes off 24 dB, 24 takes 48, 48 takes 96")
{
    // Key Listen plays what the Gate hears, so it shows the filtered key. Butterworth cuts of order n take off
    // 10 log10 (1 + 4^(2n)) dB two octaves past their frequency.
    const auto heardDb = [] (double slope, bool highPass) {
        const double toneHz = highPass ? 250.0 : 4000.0;
        gate1::Settings settings;
        if (highPass)
            settings = { .detectionSource = DetectionSource::External, .keyHighPassOn = true, .keyHighPassHz = 1000.0,
                         .keyFilterSlope = slope, .keyListen = true };
        else
            settings = { .detectionSource = DetectionSource::External, .keyLowPassOn = true, .keyLowPassHz = 1000.0,
                         .keyFilterSlope = slope, .keyListen = true };
        auto engineHeld = prepared (settings);
        auto& engine = *engineHeld;
        const auto key = sine (1, second, 1.0, toneHz);
        auto output = constant (2, second, 0.0f);
        play (engine, output, key);
        // The last half second, settled: a sine of amplitude a has an RMS of a / sqrt 2.
        double sum = 0.0;
        const auto& heard = output[0];
        for (size_t i = heard.size() / 2; i < heard.size(); ++i)
            sum += static_cast<double> (heard[i]) * heard[i];
        const double rms = std::sqrt (sum / static_cast<double> (heard.size() / 2));
        return 20.0 * std::log10 (rms * std::sqrt (2.0));
    };
    for (const bool highPass : { true, false })
    {
        CAPTURE (highPass);
        for (const auto [slope, order] : { std::pair { 12.0, 2 }, std::pair { 24.0, 4 }, std::pair { 48.0, 8 } })
        {
            CAPTURE (slope);
            const double expected = -10.0 * std::log10 (1.0 + std::pow (4.0, 2.0 * order));
            CHECK (std::abs (heardDb (slope, highPass) - expected) < 0.5);
        }
    }
}

TEST_CASE ("A steeper Key Filter Slope lets the Gate ignore a bleed the gentle one lets through")
{
    // A loud 400 Hz bleed in the key, an octave and a third under the Key High-Pass at 1 kHz, on a quiet track under
    // Gate Threshold: at 12 dB/oct the bleed still reaches Gate Threshold and opens the Gate; at 48 it is far under, and
    // the Gate closes by Gate Range.
    const auto key = sine (1, second, 0.5, 400.0);
    const auto played = [&key] (double slope) {
        auto engineHeld = prepared ({ .thresholdDb = -40.0, .detectionSource = DetectionSource::External, .keyHighPassOn = true,
                                      .keyHighPassHz = 1000.0, .keyFilterSlope = slope });
        auto& engine = *engineHeld;
        auto output = constant (2, second, 0.001f);
        play (engine, output, key);
        return output[0].back();
    };
    CHECK (std::abs (played (12.0) - 0.001f) < 1.0e-9f); // open: the audio as it came
    CHECK_THAT (played (48.0), WithinRel (0.001f * 0.01f, 1.0e-3f));
}

TEST_CASE ("The Engine plays the same however the host cuts its blocks")
{
    const gate1::Settings settings { .thresholdDb = -20.0, .ratio = 3.0, .kneeDb = 6.0, .lookaheadOn = true };
    auto whole = sine (2, second, 0.3, 220.0);
    for (auto& channel : whole)
        for (size_t i = 0; i < channel.size(); ++i)
            channel[i] *= static_cast<float> (0.5 + 0.5 * std::sin (2.0 * std::numbers::pi * 3.0 * static_cast<double> (i) / sampleRate));
    auto cut = whole;
    auto aHeld = prepared (settings);
    auto& a = *aHeld;
    play (a, whole, {}, 512);
    auto bHeld = prepared (settings);
    auto& b = *bHeld;
    play (b, cut, {}, 37);
    CHECK (whole == cut);
}

TEST_CASE ("A snare hit bridges a short gap and keeps a low ring above the closing level audible")
{
    // After a closed lead-in, a 5 ms burst, 6 ms gap, then 80 Hz at -44.4 dB, between Open and Close.
    auto drum = constant (1, second, 0.0f);
    plugkit::test::Noise noise (115);
    for (int i = 24000; i < 24240; ++i)
        drum[0][static_cast<size_t> (i)] = 0.2f * noise();
    const auto ring = sine (1, 12000, 0.006, 80.0);
    std::copy (ring.front().begin(), ring.front().end(), drum.front().begin() + 24528);
    const auto input = drum;
    const auto run = [&] (double hysteresis) {
        auto engine = prepared ({ .holdMs = 0.0, .releaseMs = 5.0, .hysteresisDb = hysteresis }, 1);
        auto output = input;
        play (*engine, output);
        return output;
    };
    const auto kept = run (6.0);
    const auto cut = run (0.0);
    // Include the first peak and every subsequent half cycle. A gap longer than the level hold would lose the ring.
    for (size_t i = 24528 + 150; i < 36528; i += 300)
    {
        CHECK_THAT (kept[0][i], WithinRel (input[0][i], 0.001f));
        if (i > 28000)
            CHECK_THAT (cut[0][i], WithinRel (0.01f * input[0][i], 0.001f));
    }
}

TEST_CASE ("An External Key High-Pass rejects kick bleed but lets the snare open the Gate")
{
    auto key = constant (1, second, 0.0f);
    const auto kick = sine (1, 4800, 0.1, 60.0);
    std::copy (kick.front().begin(), kick.front().end(), key.front().begin() + 12000);
    plugkit::test::Noise noise (44);
    for (int i = 30000; i < 30480; ++i)
        key[0][static_cast<size_t> (i)] = 0.2f * noise();
    for (const bool filter : { false, true })
    {
        auto engine = prepared ({ .releaseMs = 10.0, .detectionSource = DetectionSource::External,
                                  .keyHighPassOn = filter, .keyHighPassHz = 1000.0 }, 1);
        auto audio = constant (1, second, 0.1f);
        play (*engine, audio, key);
        const auto& wet = audio.front();
        CHECK_THAT (*std::max_element (wet.begin() + 12000, wet.begin() + 18000),
                    WithinRel (filter ? 0.001f : 0.1f, 0.001f));
        CHECK_THAT (wet[29999], WithinRel (0.001f, 0.001f));
        CHECK_THAT (wet[30479], WithinRel (0.1f, 0.001f));
    }
}

TEST_CASE ("PlugKit Auto Gate admits a quiet close-mic hit and its ring below a fixed threshold")
{
    // gate1 exposes manual timing. Exercise the pinned stage directly for its optional automatic setting.
    for (const bool automatic : { false, true })
    {
        plugkit::dynamics::GateStage stage;
        stage.prepare (sampleRate, 1);
        stage.setSettings ({ .on = true, .automatic = automatic, .rangeDb = 40.0, .releaseMs = 10.0 },
                           DetectionSource::Internal, {}, true);
        auto drum = constant (1, second, 0.00001f);
        plugkit::test::Noise noise (44);
        for (int i = 12000; i < 12480; ++i)
            drum[0][static_cast<size_t> (i)] = 0.008f * noise();
        const auto ring = sine (1, 9600, 0.002, 200.0);
        std::copy (ring.front().begin(), ring.front().end(), drum.front().begin() + 12480);
        auto& wet = drum.front();
        const float hit = wet[12479];
        for (int i = 0; i < second; i += plugkit::runSamples)
        {
            float* channel = wet.data() + i;
            stage.startRun();
            stage.process ({ &channel, 1, plugkit::runSamples }, nullptr);
        }
        const float gain = automatic ? 1.0f : 0.01f;
        CHECK_THAT (wet[11999], WithinRel (0.0000001f, 0.001f));
        CHECK_THAT (wet[12479], WithinRel (hit * gain, 0.001f));
        CHECK_THAT (wet[21840 + 60], WithinRel (0.002f * gain, 0.001f));
        CHECK_THAT (wet.back(), WithinRel (0.0000001f, 0.001f));
    }
}

TEST_CASE ("Drums completes a cubic opening in one Attack and leaves Duck unchanged")
{
    auto input = constant (1, second, 0.0001f);
    std::fill_n (input[0].begin() + 24000, 4800, 0.25f);
    const auto render = [&] (bool fast, GateMode mode, int block) {
        auto engine = prepared ({ .gateMode = mode, .attackMs = 1.0, .releaseMs = 25.0,
                                 .style = fast ? plugkit::dynamics::GateStyle::Drums : plugkit::dynamics::GateStyle::Classic }, 1);
        auto output = input;
        play (*engine, output, {}, block);
        return output;
    };
    const auto normal = render (false, GateMode::Gate, blockSize);
    const auto fast = render (true, GateMode::Gate, blockSize);
    const auto loss = [] (const Channels& audio) { return -20.0 * std::log10 (audio[0][24047] / 0.25); };
    CHECK_THAT (loss (normal), WithinRel (40.0 / std::exp (1.0), 0.001));
    CHECK (loss (fast) < 0.001);
    CHECK_THAT (-20.0 * std::log10 (fast[0][24023] / 0.25), WithinRel (5.0, 0.001));
    CHECK (fast == render (true, GateMode::Gate, 37));
    CHECK (std::equal (fast[0].begin(), fast[0].begin() + 24000, normal[0].begin()));
    CHECK (std::equal (fast[0].begin() + 28800, fast[0].end(), normal[0].begin() + 28800));
    CHECK (render (true, GateMode::Duck, 37) == render (false, GateMode::Duck, 37));
}

TEST_CASE ("Drums separates a quiet ghost note from bleed and repeats after a transport restart")
{
    using plugkit::dynamics::GateStyle;
    // Alternating 2 ms bursts at -41 and -39 dBFS surround the -40 dB threshold.
    const auto input = constant (1, second, 0.1f);
    auto key = constant (1, second, 0.0f);
    for (int i = 0; i < 4; ++i)
    {
        const auto burst = sine (1, 96, std::pow (10.0, (i % 2 == 0 ? -41.0 : -39.0) / 20.0));
        std::copy (burst.front().begin(), burst.front().end(), key.front().begin() + 12000 + i * 9600);
    }
    auto engine = prepared ({ .holdMs = 0.0, .releaseMs = 10.0, .hysteresisDb = 0.0,
                              .detectionSource = DetectionSource::External, .style = GateStyle::Drums }, 1);
    auto wet = input;
    play (*engine, wet, key);
    for (size_t i = 0; i < 4; ++i)
        CHECK_THAT (wet[0][12000 + i * 9600 + 72], WithinRel (i % 2 == 0 ? 0.001f : 0.1f, 0.001f));
    engine->prepare (sampleRate, blockSize, 1);
    auto replay = input;
    play (*engine, replay, key, 61);
    CHECK (wet == replay);
}
