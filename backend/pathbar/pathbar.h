#pragma once
#include <string>
#include <vector>

struct PathPart {
    std::string label;
    std::string path;
};

// Everything the address bar needs that is not drawing. Paths here are absolute and have no trailing "/",
// or they are a location that is not one folder on disk: the Trash, or Recent.
namespace PathBar {

inline constexpr const char* kTrashLocation = "trash:///";
inline constexpr const char* kRecentLocation = "recent:///";
bool isVirtual(const std::string& path);

std::string homeDirectory();
std::string fileUrl(const std::string& path);      // file:///home/me/My%20File
std::string shareable(const std::string& path);    // as it means something outside this app: a server's file by its address
std::string normalize(const std::string& path);    // removes "." and ".." and repeated or trailing "/"
bool isTop(const std::string& path);                // nothing to go up to: "/", the phone's storage, one of its cards or a WebDAV server
std::string parent(const std::string& path);       // the parent folder; "/" stays "/"
std::string baseName(const std::string& path);
std::string tabTitle(const std::string& path);     // "Home", "Trash" and "/" for those folders

bool isDirectory(const std::string& path);

// "/home/me" gives "/", "home" and "me", each with the path it goes to.
std::vector<PathPart> split(const std::string& path);

// The folders directly inside `path`, in natural order.
std::vector<PathPart> subfolders(const std::string& path, bool showHidden);

// What the user typed, as an absolute path: handles ~, relative paths and file:// addresses.
std::string resolve(const std::string& typed, const std::string& currentFolder);

// Folders that complete what the user has typed so far.
std::vector<PathPart> suggestions(const std::string& typed, const std::string& currentFolder,
                                  bool showHidden, std::size_t limit);

} // namespace PathBar
