#include "../Source/Core/FactoryPresets.h"
#include "../Source/Core/Rider.h"

#include <cstdlib>
#include <iostream>

namespace
{
constexpr int blockSize = 480;
constexpr double sampleRate = 48000.0;

void require(bool condition, const char* message)
{
    if (!condition)
    {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}

struct Fixture
{
    openrider::Rider rider;
    openrider::Settings settings;

    Fixture() { rider.prepare(sampleRate); }

    float feed(float voice, float music, bool connected = false, int blocks = 300)
    {
        float vocals[blockSize], backing[blockSize];
        for (int i = 0; i < blockSize; ++i)
        {
            const auto tone = static_cast<float>(std::sin(2.0 * 3.14159265358979323846 * 1000.0 * i / sampleRate));
            vocals[i] = voice * tone;
            backing[i] = music * tone;
        }
        const float* v[] { vocals };
        const float* b[] { backing };
        float gain = 0.0f;
        for (int i = 0; i < blocks; ++i)
        {
            rider.measure(v, 1, b, connected ? 1 : 0, blockSize);
            gain = rider.ride(settings, blockSize);
            require(std::abs(gain) <= settings.range, "gain remains within Range in every block");
        }
        return gain;
    }
};
}

int main()
{
    Fixture f;
    f.settings.range = 12.0f;
    const auto boost = f.feed(0.035f, 0.0f);
    require(boost > 0.0f && std::abs(f.rider.vocalLevel + boost - f.settings.target) < 0.05f,
            "quiet vocal rises to the absolute target");
    require(std::abs(f.rider.vocalLevel - (-32.25f)) < 0.3f, "1 kHz K-weighting reference");
    require(f.feed(0.5f, 0.0f) < -11.95f, "loud vocal reaches the cut limit");
    require(f.feed(0.008f, 0.0f) > 11.95f, "quiet vocal reaches the boost limit");
    const auto briefHold = f.feed(0.0f, 0.0f, false, 6);
    require(briefHold > 11.0f, "brief pause holds gain without pumping");
    const auto relaxed = f.feed(0.0f, 0.0f, false, 300);
    require(std::abs(relaxed) < 0.05f, "extended silence relaxes boosted gain toward 0 dB");
    require(std::abs(f.feed(0.00004f, 0.0f)) < 0.05f, "low-level noise below gate stays near 0 dB");

    // Fast onset after silence must cut immediately without waiting for the 400 ms window.
    Fixture onset;
    onset.settings.range = 12.0f;
    onset.settings.attackMs = 40.0f;
    onset.feed(0.0f, 0.0f, false, 100);
    const auto onsetGain = onset.feed(0.35f, 0.0f, false, 3);
    require(onsetGain < -1.0f, "loud onset after silence begins cutting within 30 ms");

    // Rapid drop (phrase tail) should not boost while fast level is well below the 400 ms average.
    Fixture tail;
    tail.settings.range = 12.0f;
    const auto steadyGain = tail.feed(0.10f, 0.0f, false, 100);
    const auto tailGain = tail.feed(0.015f, 0.0f, false, 3);
    require(tailGain <= steadyGain + 0.01f, "phrase fade-out tail does not trigger boost");

    // DelayLine lookahead sample accuracy and reset.
    openrider::DelayLine delay;
    delay.prepare(sampleRate, 2, 50.0f);
    constexpr int delaySamples = 720; // 15 ms at 48 kHz
    std::vector<float> left(1000, 0.0f), right(1000, 0.0f);
    left[0] = 1.0f;
    right[0] = -0.5f;
    float* ptrs[] { left.data(), right.data() };
    delay.process(ptrs, 2, static_cast<int>(left.size()), 0);
    require(left[0] == 1.0f && right[0] == -0.5f, "zero-sample delay passes audio through");

    delay.reset();
    std::fill(left.begin(), left.end(), 0.0f);
    std::fill(right.begin(), right.end(), 0.0f);
    left[0] = 1.0f;
    right[0] = -0.5f;
    delay.process(ptrs, 2, static_cast<int>(left.size()), delaySamples);
    require(left[0] == 0.0f && left[delaySamples - 1] == 0.0f && left[delaySamples] == 1.0f,
            "lookahead delay shifts left channel by exact sample count");
    require(right[delaySamples] == -0.5f, "lookahead delay shifts right channel by exact sample count");

    Fixture side;
    side.settings.follow = true;
    side.settings.offset = 2.0f;
    const auto follow = side.feed(0.08f, 0.12f, true);
    require(std::abs(follow - (20.0f * std::log10(1.5f) + 2.0f)) < 0.05f, "backing plus offset is the target");
    const auto louder = side.feed(0.08f, 0.16f, true);
    require(louder > follow, "louder backing raises the vocal ride");
    const auto fallback = side.feed(0.08f, 0.0f, true);
    require(std::abs(side.rider.vocalLevel + fallback - side.settings.target) < 0.05f,
            "silent sidechain falls back to absolute");

    constexpr float quietInterruption = 0.009f;
    Fixture stock;
    stock.feed(0.0f, 0.0f, false, 100);
    require(stock.feed(quietInterruption, 0.0f, false, 20) > 3.0f,
            "stock settings boost a short above-gate signal");

    std::array<float, openrider::factoryPresets.size()> loudOnsets {};
    for (std::size_t i = 0; i < openrider::factoryPresets.size(); ++i)
    {
        const auto& preset = openrider::factoryPresets[i];
        Fixture vocal;
        vocal.settings.range = preset.rangeDb;
        vocal.settings.attackMs = preset.attackMs;
        vocal.settings.releaseMs = preset.releaseMs;
        vocal.settings.gate = preset.gateLufs;
        vocal.feed(0.0f, 0.0f, false, 100);
        require(std::abs(vocal.feed(quietInterruption, 0.0f, false, 20)) < 0.01f,
                "factory presets leave a short below-gate signal alone after silence");
        loudOnsets[i] = vocal.feed(0.25f, 0.0f, false, 10);
        require(loudOnsets[i] < -0.5f, "factory presets start riding loud vocal material promptly");
        require(vocal.feed(0.25f, 0.0f) < -preset.rangeDb + 0.05f,
                "factory presets can reach the cut limit on sustained loud material");
    }
    require(loudOnsets[2] < loudOnsets[1] && loudOnsets[1] < loudOnsets[3],
            "Fast Rap reacts to loud onsets more than Pop Lead, and Slow Ballad reacts less");
    std::cout << "All rider DSP tests passed\n";
}
