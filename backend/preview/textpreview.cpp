#include "preview/textpreview.h"

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace {

constexpr std::size_t kChunk = 1024 * 1024;
constexpr std::uint64_t kKeepInMemory = 64 * 1024 * 1024;
constexpr std::uint64_t kLongestRow = 4096;          // bytes
constexpr std::uint64_t kBlockRows = 64;
constexpr std::size_t kBlocksKept = 8;
constexpr std::size_t kBinaryCheck = 64 * 1024;
constexpr int kChunksPerReport = 16;
constexpr std::uint64_t kWindowRows = 20000;
constexpr std::uint64_t kWindowEdge = 2500;

bool isContinuation(char c) { return (static_cast<unsigned char>(c) & 0xC0) == 0x80; }

// Finds the rows in text that comes in pieces
class RowSplitter {
public:
    explicit RowSplitter(std::uint64_t start) : m_start(start), m_at(start) {}

    // onRow(start, end) for every row that is complete
    template <typename OnRow>
    void feed(const char* data, std::size_t size, const OnRow& onRow)
    {
        const std::uint64_t base = m_at, stop = m_at + size;
        while (m_at < stop) {
            const std::uint64_t limit = m_start + kLongestRow;
            if (m_at < limit) {
                const std::uint64_t until = std::min(stop, limit);
                const char* from = data + (m_at - base);
                const auto* newline = static_cast<const char*>(std::memchr(from, '\n', until - m_at));
                if (!newline) {
                    m_at = until;
                    continue;
                }
                m_at += static_cast<std::uint64_t>(newline - from);
            }
            const char c = data[m_at - base];
            if (c == '\n') {
                onRow(m_start, m_at);
                m_start = ++m_at;
            } else if ((isContinuation(c) && m_at < limit + 3) || (c == '\r' && m_at == limit)) {
                ++m_at;                              // never cut inside a letter, or before a line ending
            } else {
                onRow(m_start, m_at);
                m_start = m_at;
            }
        }
    }

    template <typename OnRow>
    void finish(const OnRow& onRow)
    {
        if (m_at > m_start) onRow(m_start, m_at);
        m_start = m_at;
    }

    std::uint64_t rowStart() const { return m_start; }

private:
    std::uint64_t m_start;
    std::uint64_t m_at;
};

bool isUtf8(const std::string& text)
{
    for (std::size_t i = 0; i < text.size();) {
        const auto c = static_cast<unsigned char>(text[i]);
        const std::size_t length = c < 0x80 ? 1 : c >= 0xC2 && c < 0xE0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : c >= 0xF0 && c < 0xF5 ? 4 : 0;
        if (length == 0 || i + length > text.size()) return false;
        for (std::size_t k = 1; k < length; ++k)
            if (!isContinuation(text[i + k])) return false;
        i += length;
    }
    return true;
}

std::string readable(std::string text)
{
    if (!text.empty() && text.back() == '\r') text.pop_back();
    if (isUtf8(text)) return text;
    std::string out;                                 // an old file: take it as Latin-1
    for (const char letter : text) {
        const auto c = static_cast<unsigned char>(letter);
        if (c < 0x80) {
            out += letter;
        } else {
            out += static_cast<char>(0xC0 | (c >> 6));
            out += static_cast<char>(0x80 | (c & 0x3F));
        }
    }
    return out;
}

} // namespace

TextPreview::~TextPreview()
{
    if (m_file >= 0) close(m_file);
}

Outcome TextPreview::scan(const std::string& path, const std::function<bool()>& cancelled, const std::function<void()>& grown)
{
    const int file = open(path.c_str(), O_RDONLY | O_CLOEXEC | O_NONBLOCK);
    struct stat info {};
    if (file < 0 || fstat(file, &info) != 0 || !S_ISREG(info.st_mode)) {
        const bool denied = errno == EACCES;
        if (file >= 0) close(file);
        return {false, denied ? "You don't have permission to open this file." : "This file cannot be opened."};
    }
    {
        std::lock_guard guard(m_lock);
        m_file = file;
        m_kept = static_cast<std::uint64_t>(info.st_size) <= kKeepInMemory;
        if (m_kept) m_text.reserve(static_cast<std::size_t>(info.st_size));
    }

    std::vector<char> buffer(kChunk);
    std::vector<std::uint64_t> marks;
    std::uint64_t rows = 0;
    const auto onRow = [&](std::uint64_t start, std::uint64_t) {
        if (rows++ % kBlockRows == 0) marks.push_back(start);
    };
    const auto publish = [&](std::uint64_t end) {
        std::lock_guard guard(m_lock);
        m_marks.insert(m_marks.end(), marks.begin(), marks.end());
        marks.clear();
        m_rows = rows;
        m_end = end;
    };

    RowSplitter splitter(0);
    for (int chunk = 0;; ++chunk) {
        if (cancelled && cancelled()) return {false, "Cancelled."};
        const ssize_t got = read(file, buffer.data(), buffer.size());
        if (got < 0 && errno == EINTR) continue;
        if (got < 0) return {false, "This file cannot be read."};
        if (got == 0) break;
        const auto size = static_cast<std::size_t>(got);
        std::size_t skip = 0;
        if (chunk == 0) {
            const auto startsWith = [&](const char* mark, std::size_t length) {
                return size >= length && std::memcmp(buffer.data(), mark, length) == 0;
            };
            if (startsWith("\xFF\xFE", 2) || startsWith("\xFE\xFF", 2)) return {false, "Text in UTF-16 cannot be shown."};
            if (std::memchr(buffer.data(), '\0', std::min(size, kBinaryCheck))) return {false, "This file is not text."};
            if (startsWith("\xEF\xBB\xBF", 3)) {     // a byte order mark: not part of the text
                skip = 3;
                splitter = RowSplitter(skip);
            }
        }
        if (m_kept) {
            std::lock_guard guard(m_lock);
            m_text.append(buffer.data(), size);
        }
        splitter.feed(buffer.data() + skip, size - skip, onRow);
        publish(splitter.rowStart());
        if (grown && chunk % kChunksPerReport == 0) grown();
    }
    std::uint64_t end = splitter.rowStart();
    splitter.finish([&](std::uint64_t start, std::uint64_t stop) {
        onRow(start, stop);
        end = stop;
    });
    publish(end);
    if (rows == 0) return {false, "This file is empty."};
    return {};
}

std::uint64_t TextPreview::rowCount() const
{
    std::lock_guard guard(m_lock);
    return m_rows;
}

std::string TextPreview::row(std::uint64_t index) const
{
    std::lock_guard guard(m_lock);
    if (index >= m_rows) return {};
    const Block& found = block(index / kBlockRows);
    const std::size_t place = index % kBlockRows;
    return place < found.rows.size() ? found.rows[place] : std::string();
}

const TextPreview::Block& TextPreview::block(std::uint64_t index) const
{
    const std::uint64_t rows = std::min(kBlockRows, m_rows - index * kBlockRows);
    for (auto it = m_blocks.begin(); it != m_blocks.end(); ++it) {
        if (it->index != index) continue;
        if (it->rows.size() >= rows) return *it;
        m_blocks.erase(it);                          // read when fewer of its rows were known
        break;
    }

    const std::uint64_t start = m_marks[index], end = index + 1 < m_marks.size() ? m_marks[index + 1] : m_end;
    std::string text(static_cast<std::size_t>(end - start), '\0');
    if (m_kept) {
        text.assign(m_text, static_cast<std::size_t>(start), text.size());
    } else {
        std::size_t have = 0;
        while (have < text.size()) {
            const ssize_t got = pread(m_file, text.data() + have, text.size() - have, static_cast<off_t>(start + have));
            if (got < 0 && errno == EINTR) continue;
            if (got <= 0) break;                     // the file got shorter
            have += static_cast<std::size_t>(got);
        }
        text.resize(have);
    }

    Block made {index, {}};
    const auto onRow = [&](std::uint64_t from, std::uint64_t to) {
        made.rows.push_back(readable(text.substr(static_cast<std::size_t>(from), static_cast<std::size_t>(to - from))));
    };
    RowSplitter splitter(0);
    splitter.feed(text.data(), text.size(), onRow);
    splitter.finish(onRow);
    made.rows.resize(static_cast<std::size_t>(rows));
    if (m_blocks.size() >= kBlocksKept) m_blocks.pop_back();
    m_blocks.push_front(std::move(made));
    return m_blocks.front();
}

RowWindow TextPreview::windowFor(const RowWindow& current, std::uint64_t row, std::uint64_t total)
{
    const std::uint64_t end = current.first + current.count;
    const bool roomBefore = current.first == 0 || row >= current.first + kWindowEdge;
    const bool roomAfter = end >= total || row + kWindowEdge < end;
    if (roomBefore && roomAfter && (row < end || total == 0)) return current;

    RowWindow window;
    window.count = std::min(kWindowRows, total);
    window.first = std::min(row > kWindowRows / 2 ? row - kWindowRows / 2 : 0, total - window.count);
    return window;
}

RowWindow TextPreview::extended(const RowWindow& current, std::uint64_t total)
{
    return {current.first, std::max(current.count, std::min(kWindowRows, total - std::min(total, current.first)))};
}
