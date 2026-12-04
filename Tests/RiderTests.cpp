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
    f.feed(0.0f, 0.0f);
    const auto held = f.feed(0.0f, 0.0f, false, 1);
    require(f.feed(0.00004f, 0.0f) == held, "gate holds through silence and low-level noise");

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
    std::cout << "All rider DSP tests passed\n";
}
