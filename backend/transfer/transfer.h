#pragma once
#include "entry/entry.h"
#include "fileops/fileops.h"

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <vector>

enum class TransferKind { Copy, Move };
enum class ConflictChoice { Overwrite, Skip, KeepBoth, Cancel };

struct ConflictAnswer {
    ConflictChoice choice = ConflictChoice::Cancel;
    bool applyToAll = false;
};

struct TransferProgress {
    std::uint64_t bytesDone = 0;
    std::uint64_t bytesTotal = 0;
    std::uint64_t filesDone = 0;
    std::uint64_t filesTotal = 0;
    std::string currentName;
    std::optional<std::uint64_t> secondsLeft;    // none until there is enough to go on
};

// Guesses how long a copy still takes, from how fast it went lately. Times are milliseconds of any steady clock.
class TimeLeft {
public:
    std::optional<std::uint64_t> update(std::int64_t now, std::uint64_t done, std::uint64_t total);
    void skip(std::int64_t milliseconds);        // waiting (paused, or for an answer) is not copying time

private:
    std::optional<std::int64_t> m_start;
    std::int64_t m_sampleTime = 0;
    std::uint64_t m_sampleDone = 0;
    double m_bytesPerMs = 0;
};

struct TransferResult {
    bool cancelled = false;
    std::vector<std::string> errors;                          // sentences for the user
    std::vector<std::pair<std::string, std::string>> done;    // top-level items: from, to
    std::uint64_t merged = 0;      // folders merged into an existing folder: not in `done`, because that folder
                                   // was there before, so undoing must never touch it
    std::uint64_t skipped = 0;
};

// Copies or moves items into a folder. run() blocks, so it goes on a background thread; the others can be
// called from any thread. The safety rules:
// - A file is written under a temporary name and renamed at the end, so a cancelled or failed copy leaves
//   no half-written file, and an overwritten file is only replaced once its new content is complete.
// - A move deletes its source only after every part of it has arrived.
// - Links are copied as links, never followed.
// - A folder can't go into itself. Folders with the same name are merged, file by file.
class Transfer {
public:
    struct Events {
        std::function<void(const TransferProgress&)> progress;
        std::function<ConflictAnswer(const std::string& source, const std::string& target)> conflict;   // may block
    };

    Transfer(TransferKind kind, std::vector<std::string> sources, std::string destination, Events events);

    TransferResult run();
    void cancel();
    void setPaused(bool paused);
    bool canPause() const { return !isRemote(); }

private:
    struct Item;
    enum class Decision { Write, WriteOverExisting, Skip, Stop };

    bool shouldStop();
    void report(const std::string& name, bool force = false);
    Decision resolveConflict(const std::string& source, std::string& target, bool exists);
    bool processItem(const std::string& source, const std::string& target, bool topLevel);
    bool copyItem(const std::string& source, const std::string& target, bool overwrite);
    bool copyFolder(const std::string& source, const std::string& target);
    bool copyFile(const std::string& source, const std::string& target, bool overwrite);
    bool copyData(int from, int to, std::uint64_t size, const std::string& name);
    void measure(const std::string& path, std::uint64_t& bytes, std::uint64_t& files) const;
    void fail(const std::string& path, int error);

    bool isRemote() const;                        // with a server at one end; see remotetransfer.cpp
    TransferResult runRemote();
    bool readItem(const std::string& path, Item& item);
    bool readContents(Item& item);
    bool sendItem(const Item& item, const std::string& folder, const std::vector<Entry>& there, bool topLevel);
    Outcome sendFile(const std::string& source, const std::string& target, bool replace, std::uint64_t before);
    Outcome removeEmptied(const std::string& folder);
    void countAsDone(const Item& item, std::uint64_t bytesBefore);

    TransferKind m_kind;
    std::vector<std::string> m_sources;
    std::string m_destination;
    Events m_events;

    std::atomic<bool> m_cancelled {false};
    bool m_paused = false;
    std::mutex m_pauseLock;
    std::condition_variable m_resume;

    std::optional<ConflictChoice> m_answerForAll;
    TransferProgress m_progress;
    TimeLeft m_timeLeft;
    TransferResult m_result;
    std::int64_t m_lastReport = 0;
};
