#pragma once
#include <cstdint>
#include <optional>
#include <string>

// Text for the screen. Sizes use 1024 steps and say so: 1.5 MiB.
namespace Format {

std::string size(std::uint64_t bytes);
std::string date(std::int64_t secondsSince1970);     // local time, 2026-10-30 23:32
std::string readableDate(std::int64_t secondsSince1970);   // 30 Oct 2026, 23:32
std::string fullDate(std::int64_t secondsSince1970, std::uint32_t nanoseconds);    // 2026-10-30 23:32:05.123456789 +0530
std::string number(std::uint64_t value);             // 12,345
std::string exactSize(std::uint64_t bytes);          // 1.5 KiB (1,536 bytes)
std::string itemCount(std::size_t count);            // "1 item", "12,345 items"
std::string timeLeft(std::uint64_t seconds);         // "About 2 min left"
// A running copy: "1.2 GiB of 4.0 GiB  name.mkv  About 2 min left", the guess last so a narrow card cuts the name
// instead; without a guess it is left out.
std::string preparing(const std::string& name, std::uint64_t done);
std::string copyProgress(std::uint64_t done, std::uint64_t total, std::optional<std::uint64_t> secondsLeft, const std::string& name);

} // namespace Format
