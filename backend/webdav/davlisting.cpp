#include "webdav/davlisting.h"

#include "filetype/filetype.h"
#include "foldericons/foldericons.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <ctime>

namespace {

std::string trimmed(const std::string& text)
{
    const auto first = text.find_first_not_of(" \t\r\n");
    return first == std::string::npos ? "" : text.substr(first, text.find_last_not_of(" \t\r\n") - first + 1);
}

void appendUtf8(std::string& out, unsigned long c)
{
    if (c < 0x80) out += static_cast<char>(c);
    else if (c < 0x800) { out += static_cast<char>(0xC0 | c >> 6); out += static_cast<char>(0x80 | (c & 63)); }
    else if (c < 0x10000) {
        out += static_cast<char>(0xE0 | c >> 12);
        out += static_cast<char>(0x80 | (c >> 6 & 63));
        out += static_cast<char>(0x80 | (c & 63));
    } else if (c < 0x110000) {
        out += static_cast<char>(0xF0 | c >> 18);
        out += static_cast<char>(0x80 | (c >> 12 & 63));
        out += static_cast<char>(0x80 | (c >> 6 & 63));
        out += static_cast<char>(0x80 | (c & 63));
    }
}

std::string plainText(const std::string& xml)
{
    std::string out;
    for (std::size_t i = 0; i < xml.size(); ++i) {
        const auto end = xml[i] == '&' ? xml.find(';', i) : std::string::npos;
        if (end == std::string::npos || end - i > 10) {
            out += xml[i];
            continue;
        }
        const std::string name = xml.substr(i + 1, end - i - 1);
        if (name == "amp") out += '&';
        else if (name == "lt") out += '<';
        else if (name == "gt") out += '>';
        else if (name == "quot") out += '"';
        else if (name == "apos") out += '\'';
        else if (name.size() > 1 && name[0] == '#')
            appendUtf8(out, name[1] == 'x' ? std::strtoul(name.c_str() + 2, nullptr, 16) : std::strtoul(name.c_str() + 1, nullptr, 10));
        i = end;
    }
    return out;
}

std::string localName(const std::string& tag)         // "D:href attribute='x'" is "href"
{
    std::string name = tag.substr(0, tag.find_first_of(" \t\r\n/"));
    const auto colon = name.find(':');
    if (colon != std::string::npos) name.erase(0, colon + 1);
    std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return name;
}

std::int64_t readDate(const std::string& text)
{
    std::tm when {};
    if (!strptime(text.c_str(), "%a, %d %b %Y %H:%M:%S", &when)) return 0;
    return static_cast<std::int64_t>(timegm(&when));
}

std::string pathOnly(std::string address)
{
    const auto scheme = address.find("://");
    if (scheme != std::string::npos) {
        const auto slash = address.find('/', scheme + 3);
        address = slash == std::string::npos ? "/" : address.substr(slash);
    }
    while (address.size() > 1 && address.back() == '/') address.pop_back();
    return address;
}

} // namespace

namespace DavListing {

std::string escaped(const std::string& path)
{
    static const char digits[] = "0123456789ABCDEF";
    std::string out;
    for (const unsigned char c : path) {
        const bool plain = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')
                        || c == '/' || c == '-' || c == '_' || c == '.' || c == '~';
        if (plain) out += static_cast<char>(c);
        else out += {'%', digits[c >> 4], digits[c & 15]};
    }
    return out;
}

std::string unescaped(const std::string& text)
{
    std::string out;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const bool escape = text[i] == '%' && i + 2 < text.size() && std::isxdigit(static_cast<unsigned char>(text[i + 1]))
                         && std::isxdigit(static_cast<unsigned char>(text[i + 2]));
        out += escape ? static_cast<char>(std::stoi(text.substr(i + 1, 2), nullptr, 16)) : text[i];
        if (escape) i += 2;
    }
    return out;
}

std::vector<Item> parse(const std::string& xml)
{
    std::vector<Item> items;
    Item item;
    std::string text;
    std::size_t at = 0;
    while (at < xml.size()) {
        const auto open = xml.find('<', at);
        if (open == std::string::npos) break;
        text += plainText(xml.substr(at, open - at));
        if (xml.compare(open, 9, "<![CDATA[") == 0) {
            const auto end = xml.find("]]>", open);
            if (end == std::string::npos) break;
            text += xml.substr(open + 9, end - open - 9);
            at = end + 3;
            continue;
        }
        const bool comment = xml.compare(open, 4, "<!--") == 0;
        const auto close = xml.find(comment ? "-->" : ">", open);
        if (close == std::string::npos) break;
        at = close + (comment ? 3 : 1);
        if (comment || xml[open + 1] == '?' || xml[open + 1] == '!') continue;

        if (xml[open + 1] != '/') {
            const std::string name = localName(xml.substr(open + 1, close - open - 1));
            if (name == "response") item = {};
            else if (name == "collection") item.folder = true;
            text.clear();
            continue;
        }
        const std::string name = localName(xml.substr(open + 2, close - open - 2));
        const std::string value = trimmed(text);
        text.clear();
        if (name == "href" && item.address.empty()) item.address = pathOnly(value);
        else if (name == "getcontentlength" && !value.empty()) item.size = std::strtoull(value.c_str(), nullptr, 10);
        else if (name == "getlastmodified" && !value.empty()) item.modified = readDate(value);
        else if (name == "response" && !item.address.empty()) items.push_back(item);
    }
    return items;
}

std::vector<Entry> entries(const std::string& xml, const std::string& folder)
{
    const std::vector<Item> items = parse(xml);
    // the folder itself is in the answer too: the one with the shortest address, whatever a proxy put before it
    const auto self = std::min_element(items.begin(), items.end(), [](const Item& a, const Item& b) { return a.address.size() < b.address.size(); });
    std::vector<Entry> found;
    for (auto item = items.begin(); item != items.end(); ++item) {
        if (item == self) continue;
        Entry entry;
        entry.name = unescaped(item->address.substr(item->address.rfind('/') + 1));
        if (entry.name.empty() || entry.name == "." || entry.name == ".." || entry.name.find('/') != std::string::npos
            || entry.name.find('\0') != std::string::npos) continue;
        entry.path = folder + "/" + entry.name;
        entry.kind = item->folder ? EntryKind::Directory : EntryKind::File;
        entry.size = item->folder ? 0 : item->size;
        entry.modified = item->modified;
        entry.hidden = entry.name[0] == '.';
        detectFileType(entry);
        if (item->folder) entry.customIcon = FolderIcons::read(entry.path);
        found.push_back(std::move(entry));
    }
    return found;
}

} // namespace DavListing
