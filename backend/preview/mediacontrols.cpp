#include "preview/mediacontrols.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace MediaControls {

double steppedVolume(double volume, int steps)
{
    constexpr int kSteps = 20;
    return std::clamp(std::round(volume * kSteps) + steps, 0.0, double(kSteps)) / kSteps;
}

std::string clockText(std::int64_t milliseconds)
{
    const long long seconds = std::max<std::int64_t>(milliseconds, 0) / 1000;
    char text[40];
    if (seconds >= 3600) std::snprintf(text, sizeof text, "%lld:%02lld:%02lld", seconds / 3600, seconds / 60 % 60, seconds % 60);
    else std::snprintf(text, sizeof text, "%lld:%02lld", seconds / 60, seconds % 60);
    return text;
}

} // namespace MediaControls
