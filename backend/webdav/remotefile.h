#pragma once
#include <cstdint>
#include <functional>
#include <list>
#include <memory>
#include <string>
#include <utility>

// A file on a WebDAV server that is read here and there, without downloading the rest of it.
class RemoteFile {
public:
    // Nothing if the file is on this device, or if its size is not known.
    static std::unique_ptr<RemoteFile> open(const std::string& path, std::function<bool()> cancelled);

    std::uint64_t size() const { return m_size; }
    std::int64_t read(std::uint64_t offset, char* out, std::size_t length);      // how many bytes; -1 at the end or if it fails

private:
    RemoteFile(std::string path, std::uint64_t size, std::function<bool()> cancelled);
    const std::string* block(std::uint64_t number);

    std::string m_path;
    std::uint64_t m_size;
    std::function<bool()> m_cancelled;
    std::list<std::pair<std::uint64_t, std::string>> m_blocks;       // the last ones used, the latest first
};
