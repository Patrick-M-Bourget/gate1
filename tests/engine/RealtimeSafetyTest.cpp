#include "gate1/Engine.h"

#include <catch2/catch_test_macros.hpp>
#include <plugkit/test/AllocationGuard.h>

#include <vector>

TEST_CASE ("Engine does not allocate while processing or taking new settings")
{
    using plugkit::dynamics::DetectionSource;
    using plugkit::dynamics::GateMode;
    constexpr int blockSize = 512;
    gate1::Engine engine;
    engine.prepare (48000.0, blockSize, 2);
    std::vector<float> left (blockSize, 0.5f), right (blockSize, -0.5f), key (blockSize, 0.25f);
    float* channels[] = { left.data(), right.data() };
    const float* keyChannels[] = { key.data() };

    plugkit::test::AllocationGuard guard;
    for (int block = 0; block < 64; ++block)
    {
        // Every setting moving every block, and blocks of every length, with and without a Sidechain.
        const int samples = block % 3 == 0 ? blockSize : 1 + (block * 37) % blockSize;
        engine.setSettings ({ .gateMode = block % 4 == 1 ? GateMode::Duck : GateMode::Gate,
                              .thresholdDb = -2.0 * (block % 40),
                              .rangeDb = 2.0 * (block % 45),
                              .ratio = block % 6 == 0 ? 1.5 : 4.0,
                              .attackMs = 0.01 + block,
                              .holdMs = 30.0 * block,
                              .releaseMs = 5.0 + 60.0 * block,
                              .kneeDb = 1.0 * (block % 24),
                              .hysteresisDb = 1.0 * (block % 12),
                              .lookaheadOn = block % 7 < 3,
                              .lookaheadMs = 1.0 * (block % 11),
                              .detectionSource = block % 2 == 0 ? DetectionSource::External : DetectionSource::Internal,
                              .keyHighPassOn = block % 3 == 0,
                              .keyHighPassHz = 20.0 + 60.0 * block,
                              .keyLowPassOn = block % 5 == 0,
                              .keyLowPassHz = 20000.0 - 300.0 * block,
                              .keyListen = block % 9 == 3,
                              .output = { .gainDb = 3.0 * (block % 17) - 24.0, .pan = (block % 3) - 1.0, .phaseInvert = block % 7 == 1 },
                              .autoGain = block % 4 == 1,
                              .globalBypass = block % 5 == 4,
                              .style = static_cast<plugkit::dynamics::GateStyle> (block % 6) });
        const plugkit::ConstAudioBlock sidechain { keyChannels, 1, samples };
        engine.process ({ channels, 2, samples }, block % 4 == 3 ? nullptr : &sidechain);
    }

    REQUIRE (guard.allocations() == 0);
}
