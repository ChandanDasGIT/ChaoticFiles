#pragma once
#include "sorting/sorting.h"

#include <optional>
#include <string>

enum class ViewMode { Details = 0, Grid = 1 };

struct FolderViewChoice {
    ViewMode mode = ViewMode::Details;
    int gridSize = 96;
    SortSettings sort;

    bool operator==(const FolderViewChoice&) const = default;
};

// The view someone chose for a folder: details or grid, the grid size and the sort order. Kept in a file of this
// app, not on the folder, so folders that can't be written to remember theirs too. Each window is its own
// process, so the file is read again on every lookup and replaced whole on every change.
namespace FolderViews {

constexpr int kDefaultGridSize = 96;

std::string filePath();                              // ~/.config/ChaoticFiles/folder-views
std::optional<FolderViewChoice> find(const std::string& folder);
// The folder's own view, or `fallback` for a folder that has none.
FolderViewChoice viewFor(const std::string& folder, const FolderViewChoice& fallback);
bool remember(const std::string& folder, const FolderViewChoice& choice);

ViewMode modeFromNumber(int number);                 // anything unknown is Details
ViewMode otherMode(ViewMode mode);                   // the view button switches between the two
int gridSizeWithin(int size);                        // kept between the smallest and the largest size
int zoomedGridSize(int size, int steps);             // Ctrl+wheel: one step for each notch

} // namespace FolderViews
