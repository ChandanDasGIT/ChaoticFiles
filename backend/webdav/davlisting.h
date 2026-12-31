#pragma once
#include "entry/entry.h"

#include <string>
#include <vector>

// What a WebDAV server answers when asked what is in a folder (RFC 4918).
namespace DavListing {

struct Item {
    std::string address;            // as the server wrote it, without the host
    bool folder = false;
    std::uint64_t size = 0;
    std::int64_t modified = 0;
};

std::vector<Item> parse(const std::string& xml);

// The items as entries of the folder, without the folder itself. Names that could lead out of the folder are left out.
std::vector<Entry> entries(const std::string& xml, const std::string& folder);

std::string escaped(const std::string& path);       // for an address: "/a b" becomes "/a%20b"
std::string unescaped(const std::string& text);

} // namespace DavListing
