#pragma once
#include "fileops/fileops.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

// A file another app shares. Often it has no path, only its content, which then has to be copied before it can be sent.
struct SharedFile {
    // Writes the content to `target`, calling `wrote` with the size of each piece until that returns false. False if it failed.
    using Copy = std::function<bool(const std::string& target, const std::function<bool(std::uint64_t)>& wrote)>;

    std::string name;                  // as the other app calls it: anything, or empty
    std::string path;                  // empty if there is only the content
    Copy copy;
};

// The files to send for what was shared. The copies are deleted with this object.
class SharedFiles {
public:
    explicit SharedFiles(std::vector<SharedFile> files);
    ~SharedFiles();
    SharedFiles(const SharedFiles&) = delete;
    SharedFiles& operator=(const SharedFiles&) = delete;

    const std::vector<std::string>& paths() const { return m_paths; }
    // Makes the copies. `progress` gets the name and the bytes copied of it.
    Outcome fetch(const std::function<void(const std::string&, std::uint64_t)>& progress, const std::function<bool()>& cancelled);

    static std::string safeName(const std::string& wanted, const std::vector<std::string>& taken);     // one that stays in its folder

private:
    std::vector<SharedFile> m_files;
    std::vector<std::string> m_paths;
    std::string m_folder;              // empty if nothing has to be copied
};
