#pragma once
#include "fileops/fileops.h"

#include <cstdint>
#include <deque>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

// The rows a view holds at one time. A view of millions of rows gets so tall that drawing it loses precision,
// so it holds a part of them, which moves along with the reader.
struct RowWindow {
    std::uint64_t first = 0;
    std::uint64_t count = 0;
    bool operator==(const RowWindow&) const = default;
};

// A text file of any size, read row by row. A row is a line; a line too long to lay out at once becomes several.
// scan() runs on a background thread, and the rows found so far can be read meanwhile. A small file is kept in
// memory; of a big one only the place of every 64th row is, and its rows are read from the disk when asked for.
class TextPreview {
public:
    TextPreview() = default;
    ~TextPreview();
    TextPreview(const TextPreview&) = delete;
    TextPreview& operator=(const TextPreview&) = delete;

    // `grown` is called now and then while there are more rows. Fails for a file that is not text.
    Outcome scan(const std::string& path, const std::function<bool()>& cancelled, const std::function<void()>& grown);

    std::uint64_t rowCount() const;
    std::string row(std::uint64_t index) const;      // always valid UTF-8, without its line ending

    // The window to use for reading at `row`: the same one while `row` is well inside it.
    static RowWindow windowFor(const RowWindow& current, std::uint64_t row, std::uint64_t total);
    static RowWindow extended(const RowWindow& current, std::uint64_t total);      // once more rows are known

private:
    struct Block {
        std::uint64_t index = 0;
        std::vector<std::string> rows;
    };
    const Block& block(std::uint64_t index) const;

    mutable std::mutex m_lock;
    int m_file = -1;
    bool m_kept = false;                             // the whole text is in m_text
    std::string m_text;
    std::vector<std::uint64_t> m_marks;              // where every 64th row starts
    std::uint64_t m_rows = 0;
    std::uint64_t m_end = 0;                         // where the last row found so far ends
    mutable std::deque<Block> m_blocks;              // the ones read last
};
