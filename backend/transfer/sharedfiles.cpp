#include "transfer/sharedfiles.h"

#include "pathbar/pathbar.h"
#include "webdav/webdav.h"

#include <algorithm>
#include <atomic>
#include <filesystem>

SharedFiles::SharedFiles(std::vector<SharedFile> files)
    : m_files(std::move(files))
{
    static std::atomic<int> number {0};
    std::vector<std::string> names;
    for (const SharedFile& file : m_files) {
        if (!file.path.empty()) {
            m_paths.push_back(file.path);
            continue;
        }
        if (m_folder.empty()) m_folder = WebDav::copiesFolder() + "/shared-" + std::to_string(++number);
        names.push_back(safeName(file.name, names));
        m_paths.push_back(m_folder + "/" + names.back());
    }
}

SharedFiles::~SharedFiles()
{
    std::error_code error;
    if (!m_folder.empty()) std::filesystem::remove_all(m_folder, error);
}

std::string SharedFiles::safeName(const std::string& wanted, const std::vector<std::string>& taken)
{
    constexpr std::size_t kLongest = 240;                       // bytes; a file system takes 255
    std::string name = wanted;
    if (name.size() > kLongest) {
        std::size_t end = kLongest;
        while (end > 0 && (static_cast<unsigned char>(name[end]) & 0xC0) == 0x80) --end;     // not inside a character
        name.resize(end);
    }
    std::replace_if(name.begin(), name.end(), [](char c) { return c == '/' || static_cast<unsigned char>(c) < ' '; }, '_');
    if (name.empty() || name == "." || name == "..") name = "Shared file";
    const auto isTaken = [&taken](const std::string& candidate) { return std::find(taken.begin(), taken.end(), candidate) != taken.end(); };
    if (!isTaken(name)) return name;
    const std::filesystem::path parts(name);
    for (int number = 2;; ++number) {
        const std::string next = parts.stem().string() + " (" + std::to_string(number) + ")" + parts.extension().string();
        if (!isTaken(next)) return next;
    }
}

Outcome SharedFiles::fetch(const std::function<void(const std::string&, std::uint64_t)>& progress, const std::function<bool()>& cancelled)
{
    if (m_folder.empty()) return {};
    std::error_code error;
    std::filesystem::create_directories(m_folder, error);
    if (error) return {false, "There is no room for a copy of the shared files."};
    for (std::size_t i = 0; i < m_files.size(); ++i) {
        if (!m_files[i].path.empty()) continue;
        const std::string name = PathBar::baseName(m_paths[i]);
        std::uint64_t done = 0;
        progress(name, 0);
        const bool copied = m_files[i].copy(m_paths[i], [&](std::uint64_t count) {
            progress(name, done += count);
            return !cancelled();
        });
        if (cancelled()) return {false, {}};
        if (!copied) return {false, "\"" + name + "\" could not be read from the other app, or there is no room for a copy of it."};
    }
    return {};
}
