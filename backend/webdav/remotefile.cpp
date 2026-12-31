#include "webdav/remotefile.h"

#include "webdav/webdav.h"

#include <algorithm>
#include <cstring>

namespace {

constexpr std::uint64_t kBlockSize = 256 * 1024;
constexpr std::size_t kKeptBlocks = 16;

} // namespace

RemoteFile::RemoteFile(std::string path, std::uint64_t size, std::function<bool()> cancelled)
    : m_path(std::move(path)), m_size(size), m_cancelled(std::move(cancelled))
{
}

std::unique_ptr<RemoteFile> RemoteFile::open(const std::string& path, std::function<bool()> cancelled)
{
    Entry entry;
    if (!WebDav::isRemote(path) || !WebDav::known(path, entry) || entry.size == 0) return nullptr;
    return std::unique_ptr<RemoteFile>(new RemoteFile(path, entry.size, std::move(cancelled)));
}

const std::string* RemoteFile::block(std::uint64_t number)
{
    const auto kept = std::find_if(m_blocks.begin(), m_blocks.end(), [number](const auto& block) { return block.first == number; });
    if (kept != m_blocks.end()) {
        m_blocks.splice(m_blocks.begin(), m_blocks, kept);
        return &m_blocks.front().second;
    }
    const std::uint64_t start = number * kBlockSize;
    std::string data;
    if (!WebDav::readPart(m_path, start, std::min(kBlockSize, m_size - start), data, m_cancelled).ok) return nullptr;
    m_blocks.emplace_front(number, std::move(data));
    if (m_blocks.size() > kKeptBlocks) m_blocks.pop_back();
    return &m_blocks.front().second;
}

std::int64_t RemoteFile::read(std::uint64_t offset, char* out, std::size_t length)
{
    if (offset >= m_size) return -1;
    std::size_t done = 0;
    while (done < length && offset + done < m_size) {
        const std::uint64_t at = offset + done;
        const std::string* data = block(at / kBlockSize);
        if (!data) return done > 0 ? static_cast<std::int64_t>(done) : -1;
        const std::size_t inside = static_cast<std::size_t>(at % kBlockSize);
        const std::size_t now = std::min(length - done, data->size() - inside);
        std::memcpy(out + done, data->data() + inside, now);
        done += now;
    }
    return static_cast<std::int64_t>(done);
}
