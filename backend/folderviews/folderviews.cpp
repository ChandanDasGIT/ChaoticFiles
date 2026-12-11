#include "folderviews/folderviews.h"

#include "pathbar/pathbar.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <unistd.h>
#include <utility>
#include <vector>

namespace {

constexpr int kMinGridSize = 48;
constexpr int kMaxGridSize = 256;
constexpr int kGridStep = 16;
constexpr int kLastSortKey = static_cast<int>(SortKey::Size);

using Line = std::pair<std::string, FolderViewChoice>;

std::string configFolder()
{
    const char* config = std::getenv("XDG_CONFIG_HOME");
    return config && *config ? config : PathBar::homeDirectory() + "/.config";
}

// One folder a line: mode, grid size, sort column, ascending, then the path, last so it may hold tabs.
// A backslash and a new line in the path are written as \\ and \n.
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
        if (text[i] == '\\' && i + 1 < text.size()) {
            ++i;
            out += text[i] == 'n' ? '\n' : text[i];
        } else {
            out += text[i];
        }
    }
    return out;
}

std::optional<Line> parse(const std::string& text)
{
    std::istringstream fields(text);
    int mode = 0, grid = 0, key = 0, ascending = 0;
    if (!(fields >> mode >> grid >> key >> ascending) || fields.get() != '\t') return std::nullopt;
    std::string path;
    std::getline(fields, path);
    if (path.empty() || key < 0 || key > kLastSortKey) return std::nullopt;

    FolderViewChoice choice;
    choice.mode = FolderViews::modeFromNumber(mode);
    choice.gridSize = FolderViews::gridSizeWithin(grid);
    choice.sort = {static_cast<SortKey>(key), ascending != 0};
    return Line {unescape(path), choice};
}

std::vector<Line> readAll()
{
    std::vector<Line> lines;
    std::ifstream file(FolderViews::filePath());
    std::string text;
    while (std::getline(file, text))
        if (auto line = parse(text)) lines.push_back(std::move(*line));
    return lines;
}

} // namespace

namespace FolderViews {

std::string filePath()
{
    return configFolder() + "/ChaoticFiles/folder-views";
}

std::optional<FolderViewChoice> find(const std::string& folder)
{
    for (const auto& [path, choice] : readAll())
        if (path == folder) return choice;
    return std::nullopt;
}

FolderViewChoice viewFor(const std::string& folder, const FolderViewChoice& fallback)
{
    return find(folder).value_or(fallback);
}

bool remember(const std::string& folder, const FolderViewChoice& choice)
{
    if (folder.empty()) return false;
    std::vector<Line> lines = readAll();
    const auto found = std::find_if(lines.begin(), lines.end(), [&folder](const Line& line) { return line.first == folder; });
    if (found != lines.end()) found->second = choice;
    else lines.emplace_back(folder, choice);

    const std::filesystem::path path = filePath();
    std::error_code error;
    std::filesystem::create_directories(path.parent_path(), error);
    const std::string temporary = path.string() + ".tmp-" + std::to_string(getpid());
    {
        std::ofstream file(temporary, std::ios::trunc);
        for (const auto& [name, view] : lines)
            file << static_cast<int>(view.mode) << ' ' << view.gridSize << ' ' << static_cast<int>(view.sort.key) << ' '
                 << (view.sort.ascending ? 1 : 0) << '\t' << escape(name) << '\n';
        if (!file.flush()) {
            std::filesystem::remove(temporary, error);
            return false;
        }
    }
    std::filesystem::rename(temporary, path, error);
    if (!error) return true;
    std::filesystem::remove(temporary, error);
    return false;
}

ViewMode modeFromNumber(int number)
{
    return number == static_cast<int>(ViewMode::Grid) ? ViewMode::Grid : ViewMode::Details;
}

ViewMode otherMode(ViewMode mode)
{
    return mode == ViewMode::Grid ? ViewMode::Details : ViewMode::Grid;
}

int gridSizeWithin(int size)
{
    return std::clamp(size, kMinGridSize, kMaxGridSize);
}

int zoomedGridSize(int size, int steps)
{
    return gridSizeWithin(size + steps * kGridStep);
}

} // namespace FolderViews
