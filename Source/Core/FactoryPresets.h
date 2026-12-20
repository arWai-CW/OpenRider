#pragma once

#include <array>

namespace openrider
{
struct FactoryPreset
{
    const char* name;
    float rangeDb, attackMs, releaseMs, gateLufs;
};

inline constexpr std::array<FactoryPreset, 5> factoryPresets {{
    { "Gentle Vocal", 3.0f, 180.0f, 900.0f, -38.0f },
    { "Pop Lead", 5.0f, 120.0f, 600.0f, -40.0f },
    { "Fast Rap", 5.0f, 70.0f, 400.0f, -39.0f },
    { "Slow Ballad", 4.0f, 240.0f, 1250.0f, -43.0f },
    { "Spoken Voice", 4.0f, 160.0f, 800.0f, -36.0f },
}};
}
