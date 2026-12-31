#include "format/format.h"

#include <cstdio>
#include <ctime>

namespace Format {

std::string size(std::uint64_t bytes)
{
    if (bytes < 1024) return std::to_string(bytes) + (bytes == 1 ? " byte" : " bytes");

    static const char* const units[] = {"KiB", "MiB", "GiB", "TiB", "PiB", "EiB"};
    double value = static_cast<double>(bytes) / 1024.0;
    int unit = 0;
    while (value >= 1024.0 && unit < 5) {
        value /= 1024.0;
        ++unit;
    }
    char text[32];
    std::snprintf(text, sizeof text, value < 100.0 ? "%.1f %s" : "%.0f %s", value, units[unit]);
    return text;
}

std::string date(std::int64_t secondsSince1970)
{
    const std::time_t when = static_cast<std::time_t>(secondsSince1970);
    std::tm local {};
    if (!localtime_r(&when, &local)) return {};
    char text[32];
    std::strftime(text, sizeof text, "%Y-%m-%d %H:%M", &local);
    return text;
}

std::string readableDate(std::int64_t secondsSince1970)
{
    const std::time_t when = static_cast<std::time_t>(secondsSince1970);
    std::tm local {};
    if (!localtime_r(&when, &local)) return {};
    static const char* const months[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    char text[40];
    std::snprintf(text, sizeof text, "%d %s %d, %02d:%02d", local.tm_mday, months[local.tm_mon], local.tm_year + 1900,
                  local.tm_hour, local.tm_min);
    return text;
}

std::string fullDate(std::int64_t secondsSince1970, std::uint32_t nanoseconds)
{
    const std::time_t when = static_cast<std::time_t>(secondsSince1970);
    std::tm local {};
    if (!localtime_r(&when, &local)) return {};
    char start[32], zone[8], text[64];
    std::strftime(start, sizeof start, "%Y-%m-%d %H:%M:%S", &local);
    std::strftime(zone, sizeof zone, "%z", &local);
    std::snprintf(text, sizeof text, "%s.%09u %s", start, nanoseconds, zone);
    return text;
}

std::string number(std::uint64_t value)
{
    std::string digits = std::to_string(value);
    for (int i = static_cast<int>(digits.size()) - 3; i > 0; i -= 3)
        digits.insert(static_cast<std::size_t>(i), ",");
    return digits;
}

std::string exactSize(std::uint64_t bytes)
{
    if (bytes < 1024) return size(bytes);
    return size(bytes) + " (" + number(bytes) + " bytes)";
}

std::string itemCount(std::size_t count)
{
    return number(count) + (count == 1 ? " item" : " items");
}

std::string timeLeft(std::uint64_t seconds)
{
    if (seconds < 10) return "A few seconds left";
    if (seconds < 55) return "About " + std::to_string((seconds + 4) / 5 * 5) + " seconds left";
    const std::uint64_t minutes = (seconds + 30) / 60;
    if (minutes < 60) return "About " + std::to_string(minutes) + " min left";
    const std::uint64_t hours = minutes / 60, rest = minutes % 60;
    return "About " + std::to_string(hours) + " h" + (rest ? " " + std::to_string(rest) + " min" : std::string()) + " left";
}

std::string copyProgress(std::uint64_t done, std::uint64_t total, std::optional<std::uint64_t> secondsLeft, const std::string& name)
{
    const std::string sizes = size(done) + " of " + size(total);
    return secondsLeft ? sizes + "  " + name + "  " + timeLeft(*secondsLeft) : sizes + "  " + name;
}

std::string preparing(const std::string& name, std::uint64_t done)
{
    return done > 0 ? "Preparing " + name + "  " + size(done) : "Preparing " + name;
}

} // namespace Format
