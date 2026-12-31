#include "transfer/transfer.h"

#include "directory/directorylister.h"
#include "foldericons/foldericons.h"
#include "pathbar/pathbar.h"
#include "webdav/webdav.h"

#include <algorithm>
#include <cstdlib>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

// Copies and moves with a WebDAV server at one end or both.

struct Transfer::Item {
    Entry entry;
    std::vector<Item> children;
    std::uint64_t bytes = 0, files = 0;           // with everything inside
};

namespace {

bool readLocal(const std::string& path, Entry& entry)
{
    const std::string folder = PathBar::parent(path);
    const int fd = open(folder.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (fd < 0) return false;
    const bool found = readEntry(fd, folder, PathBar::baseName(path), entry);
    close(fd);
    return found;
}

} // namespace

bool Transfer::isRemote() const
{
    return WebDav::isRemote(m_destination)
        || std::any_of(m_sources.begin(), m_sources.end(), [](const std::string& source) { return WebDav::isRemote(source); });
}

bool Transfer::readItem(const std::string& path, Item& item)
{
    const bool remote = WebDav::isRemote(path);
    if (remote ? !WebDav::known(path, item.entry) : !readLocal(path, item.entry)) {
        if (remote) {                              // the listing it was in is gone by now
            const WebDav::Listing listing = WebDav::list(PathBar::parent(path));
            if (!listing.outcome.ok) {
                m_result.errors.push_back(listing.outcome.error);
                return false;
            }
        }
        if (!remote || !WebDav::known(path, item.entry)) {
            m_result.errors.push_back("\"" + PathBar::baseName(path) + "\" no longer exists.");
            return false;
        }
    }
    return readContents(item);
}

bool Transfer::readContents(Item& item)
{
    if (item.entry.symlink) {
        m_result.errors.push_back("\"" + item.entry.name + "\" is a link, which a server can't store.");
        return false;
    }
    if (!item.entry.isDirectory()) {
        item.bytes = item.entry.size;
        item.files = 1;
        return true;
    }
    ListResult inside = listDirectory(item.entry.path, {}, [this] { return m_cancelled.load(); });
    if (m_cancelled) return false;
    if (!inside.ok) {
        m_result.errors.push_back("\"" + item.entry.name + "\": " + inside.error);
        return false;
    }
    for (Entry& entry : inside.entries) {
        Item child;
        child.entry = std::move(entry);
        if (!readContents(child)) return false;
        item.bytes += child.bytes;
        item.files += child.files;
        item.children.push_back(std::move(child));
    }
    return true;
}

TransferResult Transfer::runRemote()
{
    const auto stop = [this] { return m_cancelled.load(); };
    const ListResult destination = listDirectory(m_destination, {}, stop);
    if (!destination.ok) {
        if (!m_cancelled) m_result.errors.push_back(destination.error);
        m_result.cancelled = m_cancelled;
        return m_result;
    }

    std::vector<Item> items;
    for (const std::string& source : m_sources) {
        if (m_destination == source || m_destination.rfind(source + "/", 0) == 0) {
            m_result.errors.push_back("\"" + PathBar::baseName(source) + "\" can't go inside itself.");
            continue;
        }
        Item item;
        if (m_cancelled || !readItem(source, item)) continue;
        m_progress.bytesTotal += item.bytes;
        m_progress.filesTotal += item.files;
        items.push_back(std::move(item));
    }
    report("", true);
    for (const Item& item : items) {
        if (shouldStop()) break;
        sendItem(item, m_destination, destination.entries, true);
    }
    m_result.cancelled = m_cancelled;
    report("", true);
    return m_result;
}

void Transfer::countAsDone(const Item& item, std::uint64_t bytesBefore)
{
    m_progress.bytesDone = bytesBefore + item.bytes;
    m_progress.filesDone += item.files;
    report(item.entry.name);
}

// true if everything of this item arrived, which is what allows a move to delete its source
bool Transfer::sendItem(const Item& item, const std::string& folder, const std::vector<Entry>& there, bool topLevel)
{
    if (shouldStop()) return false;
    const auto stop = [this] { return m_cancelled.load(); };
    const std::string& source = item.entry.path;
    std::string target = folder + "/" + item.entry.name;
    const std::uint64_t before = m_progress.bytesDone;
    const auto existing = std::find_if(there.begin(), there.end(), [&](const Entry& entry) { return entry.name == item.entry.name; });
    const bool exists = existing != there.end();
    const bool failed = [&] {
        if (!exists || source == target || existing->isDirectory() == item.entry.isDirectory()) return false;
        m_result.errors.push_back("\"" + item.entry.name + "\" exists as a " + (existing->isDirectory() ? "folder" : "file") + " there.");
        return true;
    }();
    if (failed) return false;

    const bool merge = exists && source != target && item.entry.isDirectory();
    bool replace = false;
    if (!merge) {
        Entry known;                               // the question describes it, and a change beside it drops the listing
        if (exists && WebDav::isRemote(target) && !WebDav::known(target, known)) WebDav::list(folder, stop);
        switch (resolveConflict(source, target, exists)) {
        case Decision::Write: break;
        case Decision::WriteOverExisting: replace = true; break;
        case Decision::Skip:
            ++m_result.skipped;
            countAsDone(item, before);
            return false;
        case Decision::Stop: return false;
        }
    }

    Outcome outcome;
    bool complete = true;
    const bool moving = m_kind == TransferKind::Move;
    const bool whole = !merge && WebDav::sameServer(source, target);
    if (whole) {
        outcome = moving ? WebDav::move(source, target, replace, stop) : WebDav::copy(source, target, replace, stop);
    } else if (item.entry.isDirectory()) {
        std::vector<Entry> inside;
        if (merge) {
            ListResult listing = listDirectory(target, {}, stop);
            outcome = {listing.ok, listing.error};
            inside = std::move(listing.entries);
        } else {
            outcome = FileOps::createFolder(target);
            if (outcome.ok) FolderIcons::copied(source, target);
        }
        if (outcome.ok) {
            for (const Item& child : item.children) complete = sendItem(child, target, inside, false) && complete;
            if (moving && complete) outcome = removeEmptied(source);
        }
    } else {
        outcome = sendFile(source, target, replace, before);
        if (outcome.ok && moving) outcome = FileOps::removeTree(source, stop);
    }
    if (!outcome.ok) {
        if (!m_cancelled) m_result.errors.push_back(outcome.error);
        return false;
    }
    if (whole || !item.entry.isDirectory()) countAsDone(item, before);
    if (topLevel && merge) ++m_result.merged;
    else if (topLevel && (complete || !moving)) m_result.done.emplace_back(source, target);
    return complete;
}

Outcome Transfer::removeEmptied(const std::string& folder)
{
    const ListResult left = listDirectory(folder, {});        // something may have come in since
    if (!left.ok) return {false, left.error};
    if (!left.entries.empty()) return {false, "\"" + PathBar::baseName(folder) + "\" was not deleted: something new is in it."};
    return FileOps::removeTree(folder, {});
}

Outcome Transfer::sendFile(const std::string& source, const std::string& target, bool replace, std::uint64_t before)
{
    const std::string name = PathBar::baseName(source);
    const auto stop = [this] { return m_cancelled.load(); };
    const auto progress = [&](std::uint64_t done) {
        m_progress.bytesDone = before + done;
        report(name);
    };
    if (!WebDav::isRemote(source)) return WebDav::upload(source, target, replace, progress, stop);

    if (WebDav::isRemote(target)) {                            // from one server to another, by way of this device
        std::string copy;
        const Outcome outcome = WebDav::localCopy(source, copy, {}, stop);
        return outcome.ok ? WebDav::upload(copy, target, replace, progress, stop) : outcome;
    }
    const std::string part = PathBar::parent(target) + "/." + PathBar::baseName(target) + ".part-" + std::to_string(getpid());
    Outcome outcome = WebDav::download(source, part, progress, stop);
    if (!outcome.ok) return outcome;
    if (!replace) outcome = FileOps::rename(part, target);
    else if (::rename(part.c_str(), target.c_str()) != 0) outcome = {false, "\"" + name + "\" could not be replaced."};
    if (!outcome.ok) unlink(part.c_str());
    return outcome;
}
