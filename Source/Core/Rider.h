#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace openrider
{
inline constexpr float silence = -100.0f;
inline constexpr float maxRange = 24.0f;

inline float toLoudness(double power)
{
    return power > 0.0 ? std::max(silence, static_cast<float>(-0.691 + 10.0 * std::log10(power))) : silence;
}

struct Biquad
{
    double b0, b1, b2, a1, a2;
    double z1 = 0.0, z2 = 0.0;

    double tick(double x)
    {
        const auto y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
};

class Loudness
{
public:
    void prepare(double sampleRate, int window)
    {
        constexpr double pi = 3.14159265358979323846;
        const auto k = std::tan(pi * 1681.974450955533 / sampleRate);
        constexpr double q = 0.7071752369554196;
        const auto vh = std::pow(10.0, 3.999843853973347 / 20.0);
        const auto vb = std::pow(vh, 0.4996667741545416);
        const auto a = 1.0 + k / q + k * k;
        const Biquad shelf { (vh + vb * k / q + k * k) / a, 2.0 * (k * k - vh) / a,
                             (vh - vb * k / q + k * k) / a, 2.0 * (k * k - 1.0) / a,
                             (1.0 - k / q + k * k) / a };
        const auto kh = std::tan(pi * 38.13547087602444 / sampleRate);
        const auto aq = kh / 0.5003270373238773;
        const auto ah = 1.0 + aq + kh * kh;
        const Biquad highPass { 1.0, -2.0, 1.0, 2.0 * (kh * kh - 1.0) / ah, (1.0 - aq + kh * kh) / ah };
        channels.fill({ shelf, highPass });
        powers.assign(static_cast<std::size_t>(std::max(1, window)), 0.0);
        index = count = 0;
        sum = fast = 0.0;
        fastCoeff = 1.0 - std::exp(-1.0 / (0.02 * sampleRate));
    }

    void push(const float* const* input, int numChannels, int sample)
    {
        double power = 0.0;
        for (int ch = 0; ch < std::min(numChannels, 2); ++ch)
        {
            auto& filter = channels[static_cast<std::size_t>(ch)];
            const auto y = filter[1].tick(filter[0].tick(input[ch][sample]));
            power += y * y;
        }
        sum += power - powers[index];
        powers[index] = power;
        index = (index + 1) % powers.size();
        count = std::min(count + 1, powers.size());
        fast += fastCoeff * (power - fast);
    }

    float level() const { return count == 0 ? silence : toLoudness(sum / static_cast<double>(count)); }
    float gateLevel() const { return toLoudness(fast); }

private:
    std::array<std::array<Biquad, 2>, 2> channels {};
    std::vector<double> powers;
    std::size_t index = 0, count = 0;
    double sum = 0.0, fast = 0.0, fastCoeff = 0.0;
};

struct Settings
{
    float target = -24.0f, offset = 0.0f, range = 8.0f, gate = -48.0f;
    float attackMs = 90.0f, releaseMs = 360.0f;
    bool follow = false;
};

class Rider
{
public:
    void prepare(double rate, float windowMs = 400.0f)
    {
        sampleRate = rate;
        const auto window = static_cast<int>(rate * windowMs / 1000.0);
        vocal.prepare(rate, window);
        backing.prepare(rate, window);
        gain = 0.0f;
    }

    void measure(const float* const* vocalInput, int vocalChannels,
                 const float* const* backingInput, int backingChannels, int samples)
    {
        for (int sample = 0; sample < samples; ++sample)
        {
            vocal.push(vocalInput, vocalChannels, sample);
            backing.push(backingInput, backingChannels, sample);
        }
        vocalLevel = vocal.level();
        backingLevel = backing.level();
        hasBacking = backingChannels > 0 && backingLevel > -90.0f;
    }

    float ride(const Settings& s, int samples)
    {
        const auto range = std::clamp(s.range, 0.0f, maxRange);
        gain = std::clamp(gain, -range, range);
        if (vocal.gateLevel() < s.gate || vocalLevel < s.gate)
            return gain;

        const auto target = s.follow && hasBacking ? backingLevel + s.offset : s.target;
        const auto desired = std::clamp(target - vocalLevel, -range, range);
        const auto ms = desired < gain ? s.attackMs : s.releaseMs;
        const auto alpha = 1.0 - std::exp(-samples / (sampleRate * std::max(ms, 1.0f) * 0.001));
        return gain += static_cast<float>(alpha) * (desired - gain);
    }

    float vocalLevel = silence, backingLevel = silence;
    bool hasBacking = false;

private:
    Loudness vocal, backing;
    double sampleRate = 48000.0;
    float gain = 0.0f;
};
}
