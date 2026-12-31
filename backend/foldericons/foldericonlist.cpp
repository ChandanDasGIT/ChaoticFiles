#include "foldericons/foldericonlist.h"

#include "pathbar/pathbar.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <unistd.h>

namespace {

using Icons = std::map<std::string, std::string>;

std::mutex lock;
Icons icons;
std::string loadedFrom;

// One folder a line: the icon, a tab, then the path. A backslash and a new line in the path are written as \\ and \n.
std::string escape(const std::string& path)
{
    std::string out;
    for (const char c : path) {
        if (c == '\\') out += "\\\\";
        else if (c == '\n') out += "\\n";
        else out += c;
    }
    return out;
}

std::string unescape(const std::string& text)
{
    std::string out;
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '\\' && i + 1 < text.size()) out += text[++i] == 'n' ? '\n' : text[i];
        else out += text[i];
    }
    return out;
}

bool isInside(const std::string& path, const std::string& folder)
{
    return path == folder || path.rfind(folder + "/", 0) == 0;
}

void load()
{
    const std::string path = FolderIconList::filePath();
    if (loadedFrom == path) return;
    loadedFrom = path;
    icons.clear();
    std::ifstream file(path);
    for (std::string line; std::getline(file, line);) {
        const auto tab = line.find('\t');
        if (tab != std::string::npos && tab > 0 && tab + 1 < line.size()) icons[unescape(line.substr(tab + 1))] = line.substr(0, tab);
    }
}

bool save(const Icons& changed)
{
    const std::filesystem::path path = FolderIconList::filePath();
    std::error_code error;
    std::filesystem::create_directories(path.parent_path(), error);
    const std::string temporary = path.string() + ".tmp-" + std::to_string(getpid());
    {
        std::ofstream file(temporary, std::ios::trunc);
        for (const auto& [folder, value] : changed) file << value << '\t' << escape(folder) << '\n';
        if (!file.flush()) {
            std::filesystem::remove(temporary, error);
            return false;
        }
    }
    std::filesystem::rename(temporary, path, error);
    if (error) {
        std::filesystem::remove(temporary, error);
        return false;
    }
    icons = changed;
    return true;
}

void follow(const std::string& from, const std::string& to, bool stays)
{
    std::lock_guard guard(lock);
    load();
    Icons changed = icons;
    for (const auto& [folder, value] : icons) {
        if (!isInside(folder, from)) continue;
        if (!stays) changed.erase(folder);
        changed[to + folder.substr(from.size())] = value;
    }
    if (changed != icons) save(changed);
}

} // namespace

namespace FolderIconList {

std::string filePath()
{
    const char* config = std::getenv("XDG_CONFIG_HOME");
    return (config && *config ? std::string(config) : PathBar::homeDirectory() + "/.config") + "/ChaoticFiles/folder-icons";
}

std::string find(const std::string& folder)
{
    std::lock_guard guard(lock);
    load();
    const auto found = icons.find(folder);
    return found == icons.end() ? std::string() : found->second;
}

bool set(const std::string& folder, const std::string& value)
{
    std::lock_guard guard(lock);
    load();
    Icons changed = icons;
    if (value.empty()) changed.erase(folder);
    else changed[folder] = value;
    return changed == icons || save(changed);
}

void moved(const std::string& from, const std::string& to) { follow(from, to, false); }
void copied(const std::string& from, const std::string& to) { follow(from, to, true); }

void forget(const std::string& path)
{
    std::lock_guard guard(lock);
    load();
    Icons changed = icons;
    std::erase_if(changed, [&path](const auto& icon) { return isInside(icon.first, path); });
    if (changed != icons) save(changed);
}

} // namespace FolderIconList
