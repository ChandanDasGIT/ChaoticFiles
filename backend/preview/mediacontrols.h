#pragma once
#include <cstdint>
#include <string>

// The rules of the video and audio player in quick look.
namespace MediaControls {

double steppedVolume(double volume, int steps);      // 5% a step, between silent and full
std::string clockText(std::int64_t milliseconds);    // "3:07" or "1:03:07"

} // namespace MediaControls
