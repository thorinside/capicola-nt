#include <cmath>
#include <cstdint>
#include <cstdio>
#include <limits>

#include "capicola_nt/int64_to_double.h"
#include "capicola_nt/preset_format.h"
#include "capicola_nt/live_path.h"

namespace {

int failures = 0;

#define CHECK(condition)                                                       \
    do {                                                                       \
        if (!(condition)) {                                                    \
            ++failures;                                                        \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition); \
        }                                                                      \
    } while (false)

class PassthroughChannel {
public:
    void init() {}
    void process(const float* input, float* output, std::size_t frames) {
        for (std::size_t i = 0; i < frames; ++i) {
            output[i] = input[i];
        }
    }
};

void testBipolarRatesAndOneTimeRangeConversion() {
    using namespace capicola_nt;
    CHECK(bipolarPitchRate(-10000) == -2.0f);
    CHECK(bipolarPitchRate(0) == 0.0f);
    CHECK(bipolarPitchRate(5000) == 1.0f);
    CHECK(bipolarPitchRate(10000) == 2.0f);
    CHECK(bipolarStretchRate(-10000) == -1.0f);
    CHECK(bipolarStretchRate(0) == 0.0f);
    CHECK(bipolarStretchRate(10000) == 1.0f);
    CHECK(bipolarStretchRate(-5000) == -std::pow(0.5f, 2.5f));
    CHECK(bipolarStretchRate(10100) == 1.0f);
    CHECK(pitchValueFromLegacy(-120) == -10000);
    CHECK(pitchValueFromLegacy(0) == 0);
    CHECK(pitchValueFromLegacy(120) == 10000);
    for (int pitch = -120; pitch <= 120; ++pitch) {
        const int converted = pitchValueFromLegacy(pitch);
        CHECK(std::fabs(converted - pitch * (10000.0 / 120.0)) <= 0.5);
        CHECK(converted == -pitchValueFromLegacy(-pitch));
        CHECK(pitch == 120 || converted < pitchValueFromLegacy(pitch + 1));
    }
    for (int stretch = 0; stretch <= 100; ++stretch) {
        const int converted = stretchValueFromLegacy(stretch);
        CHECK(converted == 200 * stretch - 10000);
    }
}

void testTransientPulseDoesNotRetriggerOrPause() {
    capicola_nt::TransientPulse pulse;
    CHECK(pulse.tick() == 0.0f);
    pulse.fire();
    for (int i = 0; i < 480; ++i) {
        if (i == 64 || i == 479) pulse.fire();
        CHECK(pulse.tick() == 5.0f);
    }
    CHECK(pulse.tick() == 0.0f);
    pulse.fire();
    CHECK(pulse.tick() == 5.0f);
    pulse.advanceSilent(478);
    CHECK(pulse.tick() == 5.0f);
    CHECK(pulse.tick() == 0.0f);
    pulse.fire();
    pulse.advanceSilent(500);
    CHECK(pulse.tick() == 0.0f);
    pulse.fire();
    pulse.reset();
    CHECK(pulse.tick() == 0.0f);
}

void testManualSlicePulseAcrossBlocksAndColdReset() {
    static capicola_nt::CapicolaStereoLivePath<4096> path;
    path.init();
    path.setTransientThreshold(1.0e9f);
    float input[64] = {}, left[64], right[64], inCv[64], outCv[64];
    path.triggerSlice(); // No valid history yet: neither slice nor pulse.
    path.process(input, nullptr, left, right, 64, inCv, outCv);
    for (int i = 0; i < 64; ++i) CHECK(inCv[i] == 0.0f);
    path.triggerSlice();
    for (int block = 0; block < 9; ++block) {
        if (block == 2) path.triggerSlice(); // Must not extend the pulse.
        path.process(input, nullptr, left, right, 64, inCv, outCv);
        for (int i = 0; i < 64; ++i) {
            CHECK(inCv[i] == (block * 64 + i < 480 ? 5.0f : 0.0f));
            CHECK(outCv[i] == 0.0f);
        }
    }
    path.triggerSlice();
    path.process(input, nullptr, left, right, 64); // Disconnected still ages.
    path.advanceSilent(480);
    path.process(input, nullptr, left, right, 64, inCv, outCv);
    for (int i = 0; i < 64; ++i) CHECK(inCv[i] == 0.0f);
    path.triggerSlice();
    path.process(input, nullptr, left, right, 64);
    path.init();
    path.process(input, nullptr, left, right, 64, inCv, outCv);
    for (int i = 0; i < 64; ++i) CHECK(inCv[i] == 0.0f);
}

void testOutputFollowerPulseKeepsSampleTiming() {
    static capicola_nt::CapicolaStereoLivePath<4096> path;
    path.init();
    path.setMix(0.0f);
    path.setTransientThreshold(0.5f);
    capicola::Detector reference;
    reference.Init();
    reference.SetThreshold(0.5f);
    float input[64], left[64], right[64], outCv[64];
    int remaining = 0, events = 0;
    for (int block = 0; block < 500; ++block) {
        for (int i = 0; i < 64; ++i) {
            input[i] = (block * 64 + i) % 2400 == 0 ? 0.8f : 0.0f;
        }
        path.process(input, nullptr, left, right, 64, nullptr, outCv);
        for (int i = 0; i < 64; ++i) {
            if (reference.Analyze(input[i] * 2.0f) && remaining == 0) {
                remaining = 480;
                ++events;
            }
            CHECK(outCv[i] == (remaining > 0 ? 5.0f : 0.0f));
            if (remaining > 0) --remaining;
        }
    }
    CHECK(events >= 3);
}

void testInt64ToDoubleConversion() {
    const std::int64_t values[] = {
        0,
        1,
        -1,
        std::numeric_limits<std::int32_t>::max(),
        std::numeric_limits<std::int32_t>::min(),
        (std::int64_t{1} << 32) - 1,
        std::int64_t{1} << 32,
        (std::int64_t{1} << 32) + 1,
        -(std::int64_t{1} << 32) - 1,
        -(std::int64_t{1} << 32),
        -(std::int64_t{1} << 32) + 1,
        std::numeric_limits<std::int64_t>::max(),
        std::numeric_limits<std::int64_t>::min(),
    };

    for (const std::int64_t value : values) {
        CHECK(capicola_nt::int64ToDouble(value) == static_cast<double>(value));
    }
}

void testStereoCorrespondence() {
    capicola_nt::StereoLivePath<PassthroughChannel> path;
    path.init();

    const float left[] = {1.0f, 2.0f, 3.0f, 4.0f};
    const float right[] = {-1.0f, -2.0f, -3.0f, -4.0f};
    float outLeft[4] = {};
    float outRight[4] = {};
    path.process(left, right, outLeft, outRight, 4);

    for (int i = 0; i < 4; ++i) {
        CHECK(outLeft[i] == left[i]);
        CHECK(outRight[i] == right[i]);
    }
}

void testLeftNormalizationAndRightRestore() {
    capicola_nt::StereoLivePath<PassthroughChannel> path;
    path.init();

    const float left[] = {0.1f, 0.2f, 0.3f, 0.4f};
    const float right[] = {0.9f, 0.8f, 0.7f, 0.6f};
    float outLeft[4] = {};
    float outRight[4] = {};

    path.process(left, nullptr, outLeft, outRight, 4);
    for (int i = 0; i < 4; ++i) {
        CHECK(outLeft[i] == left[i]);
        CHECK(outRight[i] == left[i]);
    }

    path.process(left, right, outLeft, outRight, 4);
    for (int i = 0; i < 4; ++i) {
        CHECK(outLeft[i] == left[i]);
        CHECK(outRight[i] == right[i]);
    }
}

void testCapicolaProcessesNormalizedStereo() {
    static capicola_nt::CapicolaStereoLivePath<4096> path;
    path.init();

    constexpr int frames = 64;
    float input[frames];
    float outLeft[frames] = {};
    float outRight[frames] = {};
    int clock = 0;

    for (int block = 0; block < 300; ++block) {
        for (int i = 0; i < frames; ++i, ++clock) {
            input[i] = std::sin(2.0 * M_PI * 220.0 * clock / 48000.0);
        }
        path.process(input, nullptr, outLeft, outRight, frames);
        for (int i = 0; i < frames; ++i) {
            CHECK(std::isfinite(outLeft[i]));
            CHECK(outLeft[i] == outRight[i]);
        }
    }

    float energy = 0.0f;
    for (float sample : outLeft) {
        energy += sample * sample;
    }
    CHECK(energy > 0.01f);
}

void testSliceBeforeFirstAudioPreservesProcessing() {
    static capicola_nt::CapicolaStereoLivePath<16384> sliced, reference;
    sliced.init();
    reference.init();
    sliced.setPitchSemitones(12.0f);
    reference.setPitchSemitones(12.0f);
    sliced.triggerSlice();

    constexpr int frames = 64;
    float input[frames];
    float outLeft[frames];
    float outRight[frames];
    float expectedLeft[frames];
    float expectedRight[frames];
    float maximumDifference = 0.0f;
    float maximumDryDifference = 0.0f;
    for (int block = 0; block < 300; ++block) {
        for (int i = 0; i < frames; ++i) {
            input[i] = 0.5f * std::sin(
                2.0 * M_PI * 233.0 * (block * frames + i) / 48000.0);
        }
        sliced.process(input, nullptr, outLeft, outRight, frames);
        reference.process(input, nullptr, expectedLeft, expectedRight, frames);
        const float* outputs[2] = {outLeft, outRight};
        const float* expected[2] = {expectedLeft, expectedRight};
        for (int channel = 0; channel < 2; ++channel) {
            for (int i = 0; i < frames; ++i) {
                const float difference = std::fabs(
                    outputs[channel][i] - expected[channel][i]);
                const float dryDifference = std::fabs(
                    outputs[channel][i] - input[i]);
                if (difference > maximumDifference) maximumDifference = difference;
                if (dryDifference > maximumDryDifference) {
                    maximumDryDifference = dryDifference;
                }
            }
        }
    }

    // There is no captured audio to slice yet: startup must sound like an
    // untouched instance, and must not remain in dry bypass.
    std::printf("startup Slice: reference difference %.6f, dry difference %.6f\n",
                maximumDifference, maximumDryDifference);
    CHECK(maximumDifference < 1.0e-6f);
    CHECK(maximumDryDifference > 0.1f);
}

void testAsymmetricTransientsKeepStereoSourceTimesClose() {
    static capicola_nt::CapicolaStereoLivePath<16384> path;
    constexpr int frames = 64;
    constexpr int totalFrames = 48000 * 8;
    constexpr int observationFrames = 12000;
    float left[frames];
    float right[frames];
    float outLeft[frames];
    float outRight[frames];

    for (int transientChannel = 0; transientChannel < 2; ++transientChannel) {
        path.init();
        path.setStretch(0.1767767f); // Midpoint: about 5.7x stretch.
        path.setTransientThreshold(2.0f);
        path.setEnvelopeSmoothing(0.0014f);
        path.setFade(960.0f);
        path.setGrainSize(32);
        double sums[2] = {};

        for (int offset = 0; offset < totalFrames; offset += frames) {
            for (int i = 0; i < frames; ++i) {
                const int sample = offset + i;
                // The common ramp marks source time in the observable audio.
                // Only one side has transients that naturally catch up playback.
                const float ramp = 0.6f * sample / totalFrames;
                const int burstSample = sample % 24000;
                const float burst = burstSample < 4000
                    ? 0.7f * std::exp(-burstSample / 300.0f) *
                        std::sin(2.0 * M_PI * 1500.0 * sample / 48000.0)
                    : 0.0f;
                left[i] = ramp + (transientChannel == 0 ? burst : 0.0f);
                right[i] = ramp + (transientChannel == 1 ? burst : 0.0f);
            }
            path.process(left, right, outLeft, outRight, frames);
            for (int i = 0; i < frames; ++i) {
                if (offset + i >= totalFrames - observationFrames) {
                    sums[0] += outLeft[i];
                    sums[1] += outRight[i];
                }
            }
        }

        const double meanLeft = sums[0] / observationFrames;
        const double meanRight = sums[1] / observationFrames;
        std::printf("stereo catch-up: transients on %d, output means %.6f / %.6f\n",
                    transientChannel, meanLeft, meanRight);
        // Near the end both outputs should play recent source material. With
        // unbounded stereo drift, the quiet side still plays the early ramp.
        CHECK(meanLeft > 0.45);
        CHECK(meanRight > 0.45);
        CHECK(std::fabs(meanLeft - meanRight) < 0.08);
    }
}

void testLivePitchAndGrainChangesRemainFinite() {
    static capicola_nt::CapicolaStereoLivePath<16384> path;
    path.init();
    path.setDrive(1.0f);
    path.setDriveCharacter(1.0f);

    constexpr int frames = 64;
    constexpr float pitchValues[] = {-12.0f, 12.0f, -6.0f, 6.0f, 0.0f};
    constexpr int grainValues[] = {32, 4096, 64, 2048, 128, 1024};
    float input[frames] = {};
    float outLeft[frames] = {};
    float outRight[frames] = {};
    std::uint32_t noiseState = 0x9e3779b9U;

    for (int block = 0; block < 12000; ++block) {
        if (block % 5 == 0) {
            const int change = block / 5;
            path.setPitchSemitones(
                pitchValues[change % static_cast<int>(
                    sizeof(pitchValues) / sizeof(pitchValues[0]))]);
            path.setGrainSize(
                grainValues[change % static_cast<int>(
                    sizeof(grainValues) / sizeof(grainValues[0]))]);
        }
        for (int i = 0; i < frames; ++i) {
            noiseState ^= noiseState << 13;
            noiseState ^= noiseState >> 17;
            noiseState ^= noiseState << 5;
            input[i] = static_cast<float>(
                static_cast<std::int32_t>(noiseState)) / 2147483648.0f;
        }
        path.process(input, nullptr, outLeft, outRight, frames);
        for (int i = 0; i < frames; ++i) {
            CHECK(std::isfinite(outLeft[i]));
            CHECK(std::isfinite(outRight[i]));
            CHECK(outLeft[i] == outRight[i]);
        }
    }
}

void testFeedbackDriveToneAndMixChangesRemainFinite() {
    static capicola_nt::CapicolaStereoLivePath<16384> path;
    path.init();
    path.setDriveCharacter(1.0f);

    constexpr int frames = 64;
    constexpr float feedbackValues[] = {0.0f, 0.5f, 1.0f, 1.5f};
    constexpr float toneValues[] = {0.002f, 0.02f, 0.2f, 0.9f};
    constexpr float driveValues[] = {0.5f, 1.0f, 2.5f, 4.0f};
    constexpr float mixValues[] = {0.0f, 0.25f, 0.75f, 1.0f};
    float input[frames] = {};
    float outLeft[frames] = {};
    float outRight[frames] = {};
    std::uint32_t noiseState = 0x243f6a88U;

    for (int block = 0; block < 20000; ++block) {
        if (block % 3 == 0) {
            const int change = block / 3;
            const int index = change % 4;
            path.setFeedback(feedbackValues[index]);
            path.setFeedbackTone(toneValues[(index + 1) % 4]);
            path.setDrive(driveValues[(index + 2) % 4]);
            path.setMix(mixValues[(index + 3) % 4]);
        }
        for (int i = 0; i < frames; ++i) {
            noiseState ^= noiseState << 13;
            noiseState ^= noiseState >> 17;
            noiseState ^= noiseState << 5;
            input[i] = 5.0f * static_cast<float>(
                static_cast<std::int32_t>(noiseState)) / 2147483648.0f;
        }
        path.process(input, nullptr, outLeft, outRight, frames);
        for (int i = 0; i < frames; ++i) {
            CHECK(std::isfinite(outLeft[i]));
            CHECK(std::isfinite(outRight[i]));
            CHECK(outLeft[i] == outRight[i]);
        }
    }
}

void testStartupWaitsForOneFadeThenFadesIn() {
    static capicola_nt::CapicolaStereoLivePath<16384> path;
    path.init();
    path.setTransientThreshold(1.0e9f);
    path.setFade(960.0f);
    float input[64], left[64], right[64];
    float previous = 0.0f, worstStep = 0.0f, late = 0.0f;
    for (int block = 0; block < 100; ++block) {
        for (int i = 0; i < 64; ++i) {
            input[i] = 0.6f * std::sin(0.03f * (block * 64 + i));
        }
        path.process(input, nullptr, left, right, 64);
        for (int i = 0; i < 64; ++i) {
            if (block * 64 + i < 960) CHECK(left[i] == 0.0f);
            worstStep = std::fmax(worstStep, std::fabs(left[i] - previous));
            previous = left[i];
            if (block >= 60) late = std::fmax(late, std::fabs(left[i]));
        }
    }
    CHECK(worstStep < 0.05f);
    CHECK(late > 0.5f);
}

void testResetDoesNotReplayStoredHistory() {
    // The keyframe rings persist and reset in constant time, so their old
    // contents must be unreachable after init().
    static capicola_nt::CapicolaStereoLivePath<4096> used, fresh;
    fresh.init();
    used.init();
    used.setFeedback(1.0f);
    used.setCombSize(1.0f);
    float input[64], left[64], right[64], expected[64], expectedRight[64];
    std::uint32_t noise = 0x1234567U;
    for (int block = 0; block < 1500; ++block) {
        for (float& sample : input) {
            noise ^= noise << 13; noise ^= noise >> 17; noise ^= noise << 5;
            sample = static_cast<std::int32_t>(noise) / 2147483648.0f;
        }
        used.process(input, nullptr, left, right, 64);
    }
    used.init();
    for (auto* path : {&used, &fresh}) {
        path->setStretch(-0.5f);
        path->setPitchRate(-1.5f);
        path->setDriveCharacter(1.0f);
        path->setFeedback(0.9f);
        path->setCombSize(0.7f);
        path->setCombSpread(0.5f);
    }
    for (int block = 0; block < 1500; ++block) {
        for (int i = 0; i < 64; ++i) {
            input[i] = 0.5f * std::sin(0.031f * (block * 64 + i));
        }
        used.process(input, nullptr, left, right, 64);
        fresh.process(input, nullptr, expected, expectedRight, 64);
        for (int i = 0; i < 64; ++i) {
            CHECK(left[i] == expected[i]);
            CHECK(right[i] == expectedRight[i]);
        }
    }
}

void testRapidSlicesDoNotClick() {
    static capicola_nt::CapicolaStereoLivePath<16384> path;
    path.init();
    path.setTransientThreshold(1.0e9f);
    path.setStretch(0.3f);
    path.setFade(480.0f);
    float input[64], left[64], right[64];
    float previous = 0.0f, worstStep = 0.0f;
    for (int block = 0; block < 1500; ++block) {
        for (int i = 0; i < 64; ++i) {
            input[i] = 0.6f * std::sin(0.03f * (block * 64 + i));
        }
        path.triggerSlice(); // Every block: far faster than one crossfade.
        path.process(input, nullptr, left, right, 64);
        for (int i = 0; i < 64; ++i) {
            CHECK(left[i] == right[i]);
            worstStep = std::fmax(worstStep, std::fabs(left[i] - previous));
            previous = left[i];
        }
    }
    std::printf("rapid slices: worst step %.4f (input slew 0.0180)\n", worstStep);
    CHECK(worstStep < 0.04f);
}

void testSilenceStaysSilentAtCoarseQuality() {
    static capicola_nt::CapicolaStereoLivePath<16384> path;
    path.init();
    path.setQuality(0.1f);
    path.setTransientThreshold(1.0e9f);
    float input[64], left[64], right[64];
    float worst = 0.0f;
    for (int block = 0; block < 1500; ++block) {
        for (int i = 0; i < 64; ++i) {
            input[i] = block < 500
                ? 0.6f * std::sin(0.03f * (block * 64 + i)) : 0.0f;
        }
        path.process(input, nullptr, left, right, 64);
        if (block < 700) continue;
        for (float sample : left) worst = std::fmax(worst, std::fabs(sample));
    }
    CHECK(worst < 1.0e-3f);
}

void testFeedbackRangeKeepsItsMeaning() {
    // At the default Drive and Character, 100% is where the loop starts to
    // sustain itself: below it a burst dies away, above it stays bounded.
    static capicola_nt::CapicolaStereoLivePath<16384> path;
    const float amounts[] = {0.75f, 1.0f, 1.5f};
    float tails[3] = {};
    for (int run = 0; run < 3; ++run) {
        path.init();
        path.setTransientThreshold(1.0e9f);
        path.setFade(960.0f);
        path.setDriveCharacter(1.0f);
        path.setFeedbackTone(0.02f);
        path.setFeedback(amounts[run]);
        float input[64], left[64], right[64];
        std::uint32_t noise = 1U;
        double energy = 0.0;
        for (int block = 0; block < 4500; ++block) {
            for (float& sample : input) {
                noise ^= noise << 13; noise ^= noise >> 17; noise ^= noise << 5;
                sample = block < 60
                    ? 0.1f * static_cast<std::int32_t>(noise) / 2147483648.0f : 0.0f;
            }
            path.process(input, nullptr, left, right, 64);
            for (float sample : left) {
                CHECK(std::isfinite(sample) && std::fabs(sample) < 2.0f);
                if (block >= 3750) energy += sample * sample;
            }
        }
        tails[run] = std::sqrt(energy / (750.0 * 64.0));
    }
    std::printf("feedback tails: 75%% %.5f, 100%% %.5f, 150%% %.5f\n",
                tails[0], tails[1], tails[2]);
    CHECK(tails[0] < 1.0e-3f);
    CHECK(tails[1] > 0.02f);
    CHECK(tails[2] > tails[1]);
}

void testSharedHitRealignsBothChannels() {
    // One hit, much quieter on the right. Whether or not that side fires by
    // itself, both source grids must land together.
    static capicola_nt::CapicolaStereoLivePath<16384> path;
    path.init();
    path.setStretch(0.1767767f);
    path.setTransientThreshold(2.0f);
    path.setEnvelopeSmoothing(0.0014f);
    path.setFade(960.0f);
    float left[64], right[64], outLeft[64], outRight[64];
    constexpr int total = 48000 * 8;
    double means[2] = {};
    int count = 0;
    for (int offset = 0; offset < total; offset += 64) {
        for (int i = 0; i < 64; ++i) {
            const int sample = offset + i, phase = sample % 24000;
            const float ramp = 0.6f * sample / total;
            const float hit = phase < 4000
                ? std::exp(-phase / 300.0f) * std::sin(0.19635f * sample) : 0.0f;
            left[i] = ramp + 0.7f * hit;
            right[i] = ramp + 0.3f * hit;
        }
        path.process(left, right, outLeft, outRight, 64);
        if (offset < total - 12000) continue;
        for (int i = 0; i < 64; ++i, ++count) {
            means[0] += outLeft[i];
            means[1] += outRight[i];
        }
    }
    CHECK(means[0] / count > 0.45);
    CHECK(std::fabs(means[0] - means[1]) / count < 0.03);
}

float noiseSample(std::uint32_t& state) {
    state ^= state << 13; state ^= state >> 17; state ^= state << 5;
    return static_cast<float>(static_cast<std::int32_t>(state)) / 2147483648.0f;
}

void testCombOnlyActsWithSizeAndFeedback() {
    using Path = capicola_nt::CapicolaStereoLivePath<16384>;
    static Path plain, combed;
    struct Case { float feedback, size, spread; bool audible; };
    const Case cases[] = {
        {0.9f, 0.0f, 1.0f, false}, // Spread alone is silent.
        {0.0f, 1.0f, 1.0f, false}, // So is the comb without Feedback.
        {0.9f, 0.5f, 0.0f, true},
        {0.9f, 1.0f, 1.0f, true},
    };
    for (const Case& test : cases) {
        plain.init(); combed.init();
        plain.setFeedback(test.feedback); combed.setFeedback(test.feedback);
        combed.setCombSize(test.size);
        combed.setCombSpread(test.spread);
        float input[64], left[64], right[64], expected[64], expectedRight[64];
        double difference = 0.0;
        for (int block = 0; block < 1500; ++block) {
            for (int i = 0; i < 64; ++i) {
                const int sample = block * 64 + i;
                input[i] = 0.5f * std::exp(-(sample % 12000) / 900.0f) *
                    std::sin(0.05f * sample);
            }
            plain.process(input, nullptr, expected, expectedRight, 64);
            combed.process(input, nullptr, left, right, 64);
            for (int i = 0; i < 64; ++i) {
                CHECK(left[i] == right[i]);
                difference += std::fabs(left[i] - expected[i]);
            }
        }
        CHECK(test.audible ? difference > 10.0 : difference == 0.0);
    }
}

void testCombStaysBoundedAtFullFeedback() {
    static capicola_nt::CapicolaStereoLivePath<16384> path;
    path.init();
    path.setFeedback(1.5f);
    path.setDriveCharacter(1.0f);
    float left[64], right[64], outLeft[64], outRight[64];
    std::uint32_t noise = 9U;
    for (int block = 0; block < 12000; ++block) {
        if (block % 40 == 0) {
            const int step = block / 40;
            path.setCombSize((step % 11) * 0.1f);
            path.setCombSpread((step % 7) / 6.0f);
            path.setGrainSize(32 << (step % 8));
            path.setFeedbackTone(step % 2 == 0 ? 0.02f : 0.9f);
            path.setStereoMode((step / 5) % 4);
        }
        for (int i = 0; i < 64; ++i) {
            left[i] = noiseSample(noise);
            right[i] = noiseSample(noise);
        }
        path.process(left, right, outLeft, outRight, 64);
        for (int i = 0; i < 64; ++i) {
            CHECK(std::isfinite(outLeft[i]) && std::fabs(outLeft[i]) < 8.0f);
            CHECK(std::isfinite(outRight[i]) && std::fabs(outRight[i]) < 8.0f);
        }
    }
}

void testRaisingFeedbackDoesNotReplayOldLoop() {
    // One path filled its comb line while Feedback was up, the other never
    // did. Neither the comb nor the band-pass may tell them apart later.
    static capicola_nt::CapicolaStereoLivePath<16384> used, fresh;
    capicola::AdaptiveComb comb;
    comb.Init();
    comb.SetSize(1.0f);
    float peak = 0.0f, replay = 0.0f;
    for (int i = 0; i < 48000; ++i) {
        if (i % 64 == 0) comb.Block(64);
        peak = std::fmax(peak, std::fabs(comb.Process(std::sin(0.02f * i))));
    }
    comb.Forget();
    for (int i = 0; i < 48000; ++i) {
        if (i % 64 == 0) comb.Block(64);
        replay = std::fmax(replay, std::fabs(comb.Process(0.0f)));
    }
    CHECK(peak > 0.5f);
    CHECK(replay == 0.0f);

    float input[64], left[64], right[64], expected[64], expectedRight[64];
    for (auto* path : {&used, &fresh}) {
        path->init();
        path->setTransientThreshold(1.0e9f);
        path->setCombSize(1.0f);
    }
    float worst = 0.0f;
    for (int block = 0; block < 1600; ++block) {
        // Feedback is on for the burst only in `used`, then off for 0.8 s.
        used.setFeedback(block < 400 || block >= 1000 ? 0.5f : 0.0f);
        fresh.setFeedback(block >= 1000 ? 0.5f : 0.0f);
        for (int i = 0; i < 64; ++i) {
            const int sample = block * 64 + i;
            input[i] = block < 390 ? 0.6f * std::sin(0.02f * sample) : 0.0f;
        }
        used.process(input, nullptr, left, right, 64);
        fresh.process(input, nullptr, expected, expectedRight, 64);
        if (block < 1000) continue;
        for (int i = 0; i < 64; ++i) {
            worst = std::fmax(worst, std::fabs(left[i] - expected[i]));
        }
    }
    std::printf("feedback raised over silence: replay %.6f\n", worst);
    CHECK(worst < 1.0e-6f);
}

void testLockedModeSlicesBothSides() {
    // Frozen on a rising ramp, a slice jumps to the current ramp value. Only
    // the left has a hit, so only Locked may move the right with it.
    static capicola_nt::CapicolaStereoLivePath<16384> path;
    float means[2][2] = {};
    for (int mode = 0; mode < 2; ++mode) {
        path.init();
        path.setStereoMode(mode == 0 ? capicola_nt::kStereoLinked
                                     : capicola_nt::kStereoLocked);
        path.setStretch(0.0f);
        path.setTransientThreshold(2.0f);
        path.setEnvelopeSmoothing(0.0014f);
        path.setFade(960.0f);
        path.setGrainSize(32);
        float left[64], right[64], outLeft[64], outRight[64];
        int count = 0;
        for (int offset = 0; offset < 57600; offset += 64) {
            for (int i = 0; i < 64; ++i) {
                const int sample = offset + i;
                const float ramp = 0.6f * sample / 57600.0f;
                const int hit = sample - 36000;
                left[i] = ramp + (hit >= 0 && hit < 4000
                    ? 0.7f * std::exp(-hit / 300.0f) * std::sin(0.19635f * hit) : 0.0f);
                right[i] = ramp;
            }
            path.process(left, right, outLeft, outRight, 64);
            if (offset < 48000) continue;
            for (int i = 0; i < 64; ++i, ++count) {
                means[mode][0] += outLeft[i];
                means[mode][1] += outRight[i];
            }
        }
        means[mode][0] /= count;
        means[mode][1] /= count;
    }
    std::printf("one-sided hit: linked %.3f / %.3f, locked %.3f / %.3f\n",
                means[0][0], means[0][1], means[1][0], means[1][1]);
    CHECK(means[0][1] < 0.2f);
    CHECK(means[1][1] > 0.3f);
}

void testMidSideAndMonoImage() {
    static capicola_nt::CapicolaStereoLivePath<16384> path;
    for (int mode : {capicola_nt::kStereoMidSide, capicola_nt::kStereoMono}) {
        path.init();
        path.setStereoMode(mode);
        path.setFeedback(0.5f);
        path.setCombSize(0.5f);
        float left[64], right[64] = {}, outLeft[64], outRight[64];
        double energy[2] = {};
        for (int block = 0; block < 1500; ++block) {
            for (int i = 0; i < 64; ++i) {
                left[i] = 0.5f * std::sin(0.03f * (block * 64 + i));
            }
            path.process(left, right, outLeft, outRight, 64);
            for (int i = 0; i < 64; ++i) {
                energy[0] += outLeft[i] * outLeft[i];
                energy[1] += outRight[i] * outRight[i];
                if (mode == capicola_nt::kStereoMono) CHECK(outLeft[i] == outRight[i]);
            }
        }
        CHECK(energy[0] > 100.0);
        // Hard-left audio stays hard left through mid/side.
        if (mode == capicola_nt::kStereoMidSide) CHECK(energy[1] < 1.0e-6 * energy[0]);
    }
}

void testStereoModeChangesAreClean() {
    // Uneven blocks, as Sample playback can produce. Freeze would hold any
    // audio decoded in the wrong format, so a centred input must stay centred.
    static capicola_nt::CapicolaStereoLivePath<16384> path;
    const int lengths[] = {4, 64, 1, 128, 20};
    for (float stretch : {1.0f, 0.0f}) {
        path.init();
        path.setTransientThreshold(1.0e9f);
        path.setStretch(stretch);
        path.setFade(480.0f);
        float input[128], left[128], right[128];
        float previous = 0.0f, worstStep = 0.0f, worstPeak = 0.0f, late = 0.0f;
        int clock = 0;
        for (int block = 0; block < 6000; ++block) {
            const int frames = lengths[block % 5];
            // Includes a change of mind during the 2 ms fade.
            if (block % 150 == 0) path.setStereoMode((block / 150) % 4);
            if (block % 450 == 1) path.setStereoMode((block / 450) % 4);
            for (int i = 0; i < frames; ++i, ++clock) {
                input[i] = 0.6f * std::sin(0.03f * clock);
            }
            path.process(input, input, left, right, frames);
            for (int i = 0; i < frames; ++i) {
                CHECK(std::fabs(left[i] - right[i]) < 1.0e-6f);
                worstStep = std::fmax(worstStep, std::fabs(left[i] - previous));
                worstPeak = std::fmax(worstPeak, std::fabs(left[i]));
                previous = left[i];
                if (block % 150 > 120) late = std::fmax(late, std::fabs(left[i]));
            }
        }
        std::printf("stereo mode changes at stretch %.0f: worst step %.4f, peak %.3f\n",
                    stretch, worstStep, worstPeak);
        CHECK(worstStep < 0.04f);
        CHECK(worstPeak < 0.75f);
        CHECK(late > 0.3f);
    }
}

void testFarSparseWindowSeekUsesBoundedFallback() {
    capicola::SparseLine<16384> line;
    line.Init();
    for (int i = 0; i < 16384; ++i) {
        line.Write({static_cast<float>(i), static_cast<double>(i)});
    }

    capicola::Window window = line.WindowAtLatest();
    line.StepWindow(window, 0.0);
    CHECK(window.index == 1);
    CHECK(window.p2->time == 0.0);
    CHECK(window.p1->time == 1.0);

    line.StepWindow(window, 16383.0);
    CHECK(window.index == 16383);
    CHECK(window.p2->time == 16382.0);
    CHECK(window.p1->time == 16383.0);

    line.Clear();
    CHECK(line.GetLatest()->value == 0.0f);
    CHECK(line.GetLatest()->time == 1.0);
}

} // namespace

int main() {
    testBipolarRatesAndOneTimeRangeConversion();
    testTransientPulseDoesNotRetriggerOrPause();
    testManualSlicePulseAcrossBlocksAndColdReset();
    testOutputFollowerPulseKeepsSampleTiming();
    testInt64ToDoubleConversion();
    testStereoCorrespondence();
    testLeftNormalizationAndRightRestore();
    testCapicolaProcessesNormalizedStereo();
    testSliceBeforeFirstAudioPreservesProcessing();
    testAsymmetricTransientsKeepStereoSourceTimesClose();
    testLivePitchAndGrainChangesRemainFinite();
    testFeedbackDriveToneAndMixChangesRemainFinite();
    testStartupWaitsForOneFadeThenFadesIn();
    testResetDoesNotReplayStoredHistory();
    testRapidSlicesDoNotClick();
    testSilenceStaysSilentAtCoarseQuality();
    testFeedbackRangeKeepsItsMeaning();
    testSharedHitRealignsBothChannels();
    testCombOnlyActsWithSizeAndFeedback();
    testCombStaysBoundedAtFullFeedback();
    testRaisingFeedbackDoesNotReplayOldLoop();
    testLockedModeSlicesBothSides();
    testMidSideAndMonoImage();
    testStereoModeChangesAreClean();
    testFarSparseWindowSeekUsesBoundedFallback();
    std::printf("live path: %s\n", failures == 0 ? "ok" : "FAILED");
    return failures == 0 ? 0 : 1;
}
