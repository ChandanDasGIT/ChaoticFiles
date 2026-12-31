#include "preview/zoom.h"

#include <algorithm>
#include <cmath>

namespace {

constexpr double kMost = 8;
constexpr double kStep = 1.25;
constexpr double kDoubleTap = 2.5;
constexpr double kClose = 0.001;             // closer than this to the full view is the full view
constexpr double kMostPixels = 24e6;         // about 96 MB once loaded

} // namespace

void Zoom::by(double factor)
{
    if (!(factor > 0)) return;
    m_level = std::clamp(m_level * factor, 1.0, kMost);
    if (m_level < 1 + kClose) m_level = 1;
}

void Zoom::step(double steps) { by(std::pow(kStep, steps)); }

void Zoom::toggle() { m_level = zoomed() ? 1 : kDoubleTap; }

double Zoom::extent(double content, double view, double level) { return std::max(content, view / level); }

double Zoom::offset(const ZoomAxis& axis, double point, double from, double to)
{
    if (axis.endless) return axis.offset + point / from - point / to;
    const double before = extent(axis.content, axis.view, from), after = extent(axis.content, axis.view, to);
    const double place = axis.offset + point / from - (before - axis.content) / 2;
    return std::clamp(place + (after - axis.content) / 2 - point / to, 0.0, std::max(0.0, after - axis.view / to));
}

PixelSpan Zoom::part(double pageStart, double pageLength, double viewStart, double viewLength, double scale)
{
    const double first = std::max(0.0, viewStart - pageStart);
    const double last = std::min(pageLength, viewStart + viewLength - pageStart);
    if (last <= first) return {};
    const int whole = static_cast<int>(std::lround(pageLength * scale));
    const int start = std::min(whole, static_cast<int>(std::floor(first * scale)));
    return {start, std::min(whole, static_cast<int>(std::ceil(last * scale))) - start};
}

PixelSize Zoom::sharpSize(PixelSize original, PixelSize shown, bool vector)
{
    double width = vector ? shown.width * kMost : original.width;
    double height = vector ? shown.height * kMost : original.height;
    const double shrink = std::min(1.0, std::sqrt(kMostPixels / std::max(1.0, width * height)));
    width *= shrink;
    height *= shrink;
    if (width <= shown.width + 1 && height <= shown.height + 1) return {};
    return {static_cast<int>(width), static_cast<int>(height)};
}
