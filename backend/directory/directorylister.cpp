#include "directory/directorylister.h"

#include "filetype/filetype.h"
#include "pathbar/pathbar.h"
#include "recent/recentfiles.h"
#include "trash/trash.h"
#include "webdav/webdav.h"

#include <atomic>
#include <cerrno>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <mutex>
#include <thread>
#include <unistd.h>

namespace {

std::string errorSentence(int error)
{
    switch (error) {
    case EACCES:
    case EPERM: return "You don't have permission to open this folder.";
    case ENOENT: return "This folder doesn't exist.";
    case ENOTDIR: return "This is not a folder.";
    default: return std::string("This folder can't be opened: ") + std::strerror(error) + ".";
    }
}

EntryKind kindFromDirent(unsigned char type)
{
    switch (type) {
    case DT_DIR: return EntryKind::Directory;
    case DT_REG: return EntryKind::File;
    case DT_SOCK: return EntryKind::Socket;
    case DT_FIFO: return EntryKind::Pipe;
    case DT_CHR: return EntryKind::CharDevice;
    case DT_BLK: return EntryKind::BlockDevice;
    default: return EntryKind::Unknown;
    }
}

} // namespace

// The Trash, from every disk. What the list shows: name as it was, date deleted, and where it came from.
static ListResult listTrash(const SortSettings& sort)
{
    ListResult result;
    result.path = PathBar::kTrashLocation;
    result.sort = sort;
    for (const TrashItem& item : Trash::list()) {
        const std::string folder = PathBar::parent(item.path);
        const int fd = open(folder.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
        if (fd < 0) continue;
        Entry entry;
        const bool found = readEntry(fd, folder, PathBar::baseName(item.path), entry);
        close(fd);
        if (!found) continue;

        entry.name = item.name;
        entry.hidden = false;                       // a trashed dotfile must not vanish from the Trash
        detectFileType(entry);
        entry.location = item.originalPath.empty() ? "Unknown" : PathBar::parent(item.originalPath);
        entry.modified = item.deletedAt;
        entry.modifiedNanos = 0;
        result.entries.push_back(std::move(entry));
    }
    sortEntries(result.entries, sort);
    result.disk = readDiskSpace(Trash::filesDirectory());
    result.ok = true;
    return result;
}

static ListResult listRecent(const SortSettings& sort)
{
    ListResult result;
    result.path = PathBar::kRecentLocation;
    result.sort = sort;
    for (const std::string& path : RecentFiles::list()) {
        const std::string folder = PathBar::parent(path);
        const int fd = open(folder.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
        if (fd < 0) continue;
        Entry entry;
        const bool found = readEntry(fd, folder, PathBar::baseName(path), entry);
        close(fd);
        if (!found) continue;
        entry.hidden = false;
        detectFileType(entry);
        entry.location = folder;
        result.entries.push_back(std::move(entry));
    }
    sortEntries(result.entries, sort);
    result.ok = true;
    return result;
}

ListResult listDirectory(const std::string& path, const SortSettings& sort,
                         const std::function<bool()>& cancelled)
{
    if (path == PathBar::kTrashLocation) return listTrash(sort);
    if (path == PathBar::kRecentLocation) return listRecent(sort);

    ListResult result;
    result.path = path;
    result.sort = sort;

    if (WebDav::isRemote(path)) {
        WebDav::Listing listing = WebDav::list(path, cancelled);
        result.ok = listing.outcome.ok;
        result.error = listing.outcome.error;
        result.entries = std::move(listing.entries);
        sortEntries(result.entries, sort);
        return result;
    }

    const int fd = open(path.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (fd < 0) {
        result.error = errorSentence(errno);
        return result;
    }
    DIR* dir = fdopendir(fd);
    if (!dir) {
        result.error = errorSentence(errno);
        close(fd);
        return result;
    }

    while (dirent* item = readdir(dir)) {
        if (cancelled && cancelled()) {
            closedir(dir);
            return result;
        }
        const std::string name = item->d_name;
        if (name == "." || name == "..") continue;

        Entry entry;
        if (!readEntry(dirfd(dir), path, name, entry)) {
            if (errno == ENOENT) continue;                 // it was deleted a moment ago
            // the name is readable but its details are not (a folder with r but no x): show what is known
            entry.name = name;
            entry.path = path == "/" ? "/" + name : path + "/" + name;
            entry.kind = kindFromDirent(item->d_type);
            entry.hidden = name[0] == '.';
        }
        detectFileType(entry);
        result.entries.push_back(std::move(entry));
    }
    closedir(dir);

    sortEntries(result.entries, sort);
    result.disk = readDiskSpace(path);
    result.ok = true;
    return result;
}

struct DirectoryLister::Job {
    std::atomic<bool> cancelled {false};
    std::mutex deliver;                    // held while the callback runs, so cancel() can wait for it
};

void DirectoryLister::start(const std::string& path, const SortSettings& sort, Callback callback)
{
    cancel();
    auto job = std::make_shared<Job>();
    m_job = job;
    std::thread([job, path, sort, callback = std::move(callback)] {
        ListResult result = listDirectory(path, sort, [&job] { return job->cancelled.load(); });
        std::lock_guard lock(job->deliver);
        if (!job->cancelled) callback(std::move(result));
    }).detach();
}

void DirectoryLister::cancel()
{
    if (!m_job) return;
    m_job->cancelled = true;
    std::lock_guard lock(m_job->deliver);  // a callback that already started finishes first
    m_job.reset();
}
