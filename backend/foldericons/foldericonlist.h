#pragma once
#include <string>

// Folder icons kept in a file of the app, for a system whose storage can't hold them on the folders. What the app
// itself does with a folder is done here too, or its icon would stay behind.
namespace FolderIconList {

std::string filePath();                              // ~/.config/ChaoticFiles/folder-icons
std::string find(const std::string& folder);
bool set(const std::string& folder, const std::string& value);       // empty value removes it
void moved(const std::string& from, const std::string& to);          // these three with everything inside
void copied(const std::string& from, const std::string& to);
void forget(const std::string& path);

} // namespace FolderIconList
