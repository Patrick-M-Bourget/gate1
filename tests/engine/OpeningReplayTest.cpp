#include "gate1/OpeningReplay.h"
#include <catch2/catch_test_macros.hpp>

TEST_CASE ("Marked opening replays a private Gate1 detector", "[opening]")
{
    using plugkit::learn::Mark;
    std::vector<float> signal (288000);
    std::array<Mark, 6> hits {}, gaps {};
    for (std::size_t i = 0; i < hits.size(); ++i)
    {
        const auto n = i * 48000;
        hits[i] = { n + 4800, n + 9600 };
        gaps[i] = { n + 36000, n + 47520 };
    }
    for (std::size_t i = 0; i < signal.size(); ++i)
    {
        const auto offset = i % 48000;
        const float level = offset >= 4800 && offset < 14400 ? 0.1f : 0.002f;
        signal[i] = level * static_cast<float> (std::sin (static_cast<double> (i) * 0.13));
    }
    const auto original = signal;
    const auto opening = gate1::replayOpening (signal, hits, gaps);
    REQUIRE (opening);
    REQUIRE (signal == original);
    CHECK (opening->separationDb >= 12);
    CHECK_FALSE (gate1::replayOpening (signal, hits, hits));
    for (auto& sample : signal) sample *= 0.5f;
    const auto shifted = gate1::replayOpening (signal, hits, gaps);
    REQUIRE (shifted);
    CHECK (std::abs (shifted->thresholdDb - opening->thresholdDb + 6.0206) < 0.01);
    signal.front() = 1.0f;
    CHECK_FALSE (gate1::replayOpening (signal, hits, gaps));
    std::fill (signal.begin(), signal.end(), 0.0f);
    CHECK_FALSE (gate1::replayOpening (signal, hits, gaps));
    std::fill (signal.begin(), signal.end(), 0.1f);
    CHECK_FALSE (gate1::replayOpening (signal, hits, gaps));
}
