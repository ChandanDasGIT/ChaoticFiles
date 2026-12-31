// Tests for the engine. No Qt and no test library: a failed CHECK prints its line and the program
// ends with a non-zero code. Files are created under a temporary folder that is removed afterwards.
#include "apps/desktopapps.h"
#include "apps/filetypegroups.h"
#include "apps/localdefaults.h"
#include "archive/archiver.h"
#include "contentinfo/contentinfo.h"
#include "directory/directorylister.h"
#include "drives/drives.h"
#include "fileops/fileops.h"
#include "foldericons/foldericonlist.h"
#include "foldericons/foldericons.h"
#include "folderviews/folderviews.h"
#include "filetype/filetype.h"
#include "mimetypes/mimetypes.h"
#include "mounts/mounts.h"
#include "update/phoneupdate.h"
#include "update/update.h"
#include "diskusage/diskusage.h"
#include "folderscan/folderscan.h"
#include "folderview/folderview.h"
#include "format/format.h"
#include "hashing/hashing.h"
#include "navigation/navigationhistory.h"
#include "network/networkshares.h"
#include "network/savedservers.h"
#include "pathbar/pathbar.h"
#include "permissions/permissions.h"
#include "phones/phones.h"
#include "places/places.h"
#include "preview/mediacontrols.h"
#include "preview/pdfpages.h"
#include "preview/previewkind.h"
#include "preview/textpreview.h"
#include "preview/zoom.h"
#include "process/process.h"
#include "albumart/albumart.h"
#include "search/filesearch.h"
#include "properties/properties.h"
#include "recent/recentfiles.h"
#include "shortcuts/shortcutmap.h"
#include "tabs/tabmanager.h"
#include "thumbnails/thumbnails.h"
#include "transfer/sharedfiles.h"
#include "transfer/transfer.h"
#include "transfer/uploadchoice.h"
#include "trash/trash.h"
#include "undo/undostack.h"
#include "watcher/folderwatcher.h"
#include "webdav/davlisting.h"
#include "webdav/remotefile.h"
#include "webdav/webdav.h"

#include <pthread.h>
#include <csignal>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <future>
#include <map>
#include <set>
#include <string>
#include <fcntl.h>
#include <linux/capability.h>
#include <sched.h>
#include <sys/file.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <mutex>
#include <thread>
#include <utility>
#include <unistd.h>

namespace fs = std::filesystem;

static int failures = 0;

#define CHECK(condition)                                                     \
    do {                                                                     \
        if (!(condition)) {                                                  \
            std::printf("FAILED line %d: %s\n", __LINE__, #condition);       \
            ++failures;                                                      \
        }                                                                    \
    } while (false)

static void touch(const fs::path& path, const std::string& text = "")
{
    std::ofstream(path) << text;
}

// Every mounted disk has its own Trash, and the tests empty the Trash: the real ones are covered with an empty
// folder that only this process sees. Returns false if one can't be covered, and then no test may run.
static bool hideRealTrashes()
{
    const std::string name = "/.Trash-" + std::to_string(getuid());
    const auto trashes = [&name] {
        std::vector<std::string> found;
        for (const Mount& mount : Mounts::all()) {
            const std::string trash = (mount.mountPoint == "/" ? "" : mount.mountPoint) + name;
            if (Trash::isTrustworthy(trash)) found.push_back(trash);
        }
        return found;
    };
    if (trashes().empty()) return true;

    const std::string user = std::to_string(getuid()), group = std::to_string(getgid());
    if (unshare(CLONE_NEWUSER | CLONE_NEWNS) != 0) return false;
    touch("/proc/self/setgroups", "deny");
    touch("/proc/self/uid_map", user + " " + user + " 1");
    touch("/proc/self/gid_map", group + " " + group + " 1");
    if (mount(nullptr, "/", nullptr, MS_REC | MS_PRIVATE, nullptr) != 0) return false;
    for (const std::string& trash : trashes()) mount("tmpfs", trash.c_str(), "tmpfs", 0, nullptr);

    // the rights that allowed this would also open folders that must stay closed in the tests
    __user_cap_header_struct header {_LINUX_CAPABILITY_VERSION_3, 0};
    __user_cap_data_struct none[2] {};
    return syscall(SYS_capset, &header, none) == 0 && trashes().empty();
}

static bool onlyTestTrash(const fs::path& root)
{
    const auto items = Trash::list();
    return std::all_of(items.begin(), items.end(),
                       [&root](const TrashItem& item) { return item.path.rfind(root.string() + "/", 0) == 0; });
}

static Entry fileEntry(const std::string& name, std::uint64_t size = 0, bool directory = false)
{
    Entry entry;
    entry.name = name;
    entry.path = "/x/" + name;
    entry.size = size;
    entry.kind = directory ? EntryKind::Directory : EntryKind::File;
    entry.hidden = name[0] == '.';
    detectFileType(entry);
    return entry;
}

static void testNaturalOrder()
{
    CHECK(naturalCompare("file2", "file10") < 0);
    CHECK(naturalCompare("file10", "file2") > 0);
    CHECK(naturalCompare("File", "file") != 0);
    CHECK(naturalCompare("abc", "ABD") < 0);
    CHECK(naturalCompare("a007", "a7") != 0);
    CHECK(naturalCompare("a1b", "a1b") == 0);
    CHECK(naturalCompare("99999999999999999999998", "99999999999999999999999") < 0);
}

static void testSorting()
{
    std::vector<Entry> entries {fileEntry("b.txt", 5), fileEntry("zdir", 0, true), fileEntry("a.txt", 9)};
    sortEntries(entries, {SortKey::Name, true});
    CHECK(entries[0].name == "zdir" && entries[1].name == "a.txt");

    sortEntries(entries, {SortKey::Name, false});
    CHECK(entries[0].name == "zdir" && entries[1].name == "b.txt");   // folders stay first

    sortEntries(entries, {SortKey::Size, true});
    CHECK(entries[1].name == "b.txt" && entries[2].name == "a.txt");
}

static void testFileTypes()
{
    Entry png = fileEntry("Photo.PNG");
    CHECK(png.category == FileCategory::Image && png.typeName == "PNG Image");

    Entry unknown = fileEntry("data.xyz");
    CHECK(unknown.typeName == "XYZ File");

    Entry plain = fileEntry("something");
    CHECK(plain.typeName == "File");

    Entry docker = fileEntry("Dockerfile");
    CHECK(docker.category == FileCategory::Code && docker.typeName == "Dockerfile");

    CHECK(fileTag(fileEntry("main.cpp")) == "CPP" && fileTag(fileEntry("a.H")) == "H");
    CHECK(fileTag(fileEntry("Main.qml")) == "QML" && fileTag(fileEntry("lib.rs")) == "RS");
    CHECK(fileTag(fileEntry("notes.txt")) == "TXT" && fileTag(fileEntry("x.swift")) == "SWIF");
    CHECK(fileTag(fileEntry("Photo.png")).empty() && fileTag(fileEntry("something")).empty());
    CHECK(fileTag(docker) == "DOCK");

    Entry dotfile = fileEntry(".bashrc");
    CHECK(dotfile.typeName == "File");

    Entry program = fileEntry("runme");
    program.mode = 0755;
    detectFileType(program);
    CHECK(program.category == FileCategory::Program);
}

static void testFormat()
{
    CHECK(Format::size(0) == "0 bytes");
    CHECK(Format::size(1) == "1 byte");
    CHECK(Format::size(1023) == "1023 bytes");
    CHECK(Format::size(1024) == "1.0 KiB");
    CHECK(Format::size(1536) == "1.5 KiB");
    CHECK(Format::size(1024ull * 1024 * 1024) == "1.0 GiB");
    CHECK(Format::itemCount(1) == "1 item");
    CHECK(Format::itemCount(1234567) == "1,234,567 items");
    CHECK(Format::itemCount(100) == "100 items");
}

static void testHistory()
{
    NavigationHistory history("/a");
    CHECK(!history.canGoBack() && !history.canGoForward());
    history.visit("/a");
    CHECK(!history.canGoBack());
    history.visit("/b");
    history.visit("/c");
    CHECK(history.goBack() && history.current() == "/b");
    CHECK(history.goBack() && history.current() == "/a");
    CHECK(!history.goBack());
    CHECK(history.goForward() && history.current() == "/b");
    history.visit("/d");
    CHECK(!history.canGoForward());
    CHECK(history.goBack() && history.current() == "/b");
}

static void testPathBar()
{
    CHECK(PathBar::normalize("/a//b/../c/") == "/a/c");
    CHECK(PathBar::normalize("/") == "/");
    CHECK(PathBar::parent("/a/b") == "/a");
    CHECK(PathBar::parent("/a") == "/");
    CHECK(PathBar::parent("/") == "/");
    CHECK(PathBar::baseName("/a/b") == "b");

    const auto parts = PathBar::split("/home/me/My Files");
    CHECK(parts.size() == 4);
    CHECK(parts[0].label == "/" && parts[0].path == "/");
    CHECK(parts[3].label == "My Files" && parts[3].path == "/home/me/My Files");
    CHECK(PathBar::split("/").size() == 1);

    const std::string home = PathBar::homeDirectory();
    CHECK(PathBar::resolve("~", "/x") == home);
    CHECK(PathBar::resolve("~/Music", "/x") == PathBar::normalize(home + "/Music"));
    CHECK(PathBar::resolve("sub/dir", "/x") == "/x/sub/dir");
    CHECK(PathBar::resolve("..", "/x/y") == "/x");
    CHECK(PathBar::resolve("  /etc/  ", "/x") == "/etc");
    CHECK(PathBar::resolve("file:///tmp/a%20b", "/x") == "/tmp/a b");
    CHECK(PathBar::resolve("", "/x") == "/x");
    CHECK(PathBar::tabTitle(home) == "Home");
    CHECK(PathBar::tabTitle("/") == "/");
}

static void testPlaces()
{
    const Place usb = Places::driveFromMountInfo(
        "36 25 8:17 / /run/media/me/My\\040USB rw,nosuid shared:1 - ext4 /dev/sdb1 rw");
    CHECK(usb.name == "My USB" && usb.path == "/run/media/me/My USB");

    CHECK(Places::driveFromMountInfo("1 2 0:3 / /proc rw - proc proc rw").path.empty());
    CHECK(Places::driveFromMountInfo("1 2 8:2 / /boot/efi rw - vfat /dev/sda1 rw").path.empty());
    CHECK(Places::driveFromMountInfo("1 2 8:2 / / rw - btrfs /dev/sda3 rw").path.empty());
    CHECK(!Places::userPlaces().empty());

    using Paths = std::vector<std::string>;
    const Paths pins {"/a", "/b", "/c", "/d"};
    CHECK(Places::placePins(pins, {"/x"}, 2) == (Paths {"/a", "/b", "/x", "/c", "/d"}));     // between two rows
    CHECK(Places::placePins(pins, {"/x"}, 0) == (Paths {"/x", "/a", "/b", "/c", "/d"}));
    CHECK(Places::placePins(pins, {"/x"}, 99) == (Paths {"/a", "/b", "/c", "/d", "/x"}));
    CHECK(Places::placePins(pins, {"/a"}, 3) == (Paths {"/b", "/c", "/a", "/d"}));           // down
    CHECK(Places::placePins(pins, {"/d"}, 1) == (Paths {"/a", "/d", "/b", "/c"}));           // up
    CHECK(Places::placePins(pins, {"/b"}, 1) == pins);                                       // onto its own place
    CHECK(Places::placePins(pins, {"/b"}, 2) == pins);
    CHECK(Places::placePins(pins, {"/c", "/x", "/x"}, 1) == (Paths {"/a", "/c", "/x", "/b", "/d"}));
    CHECK(Places::placePins({}, {"/x"}, 0) == (Paths {"/x"}));
}

static void testFolderView()
{
    FolderView view;
    std::vector<Entry> entries {fileEntry("dir", 0, true), fileEntry("a.txt", 10), fileEntry("b.txt", 20),
                                fileEntry("c.txt", 40), fileEntry(".hidden", 80)};
    sortEntries(entries, view.sort());
    view.setEntries(entries, view.sort());
    CHECK(view.count() == 4);                 // .hidden is left out

    view.setShowHidden(true);
    CHECK(view.count() == 5);
    view.setShowHidden(false);

    view.click(1, ClickMode::Replace);        // a.txt
    CHECK(view.selectedCount() == 1 && view.isSelected(1) && view.currentRow() == 1);

    view.click(3, ClickMode::Extend);
    CHECK(view.selectedCount() == 3 && view.selectedSize() == 70);

    view.click(2, ClickMode::Toggle);
    CHECK(view.selectedCount() == 2 && !view.isSelected(2));

    view.selectAll();
    CHECK(view.selectedCount() == 4);
    CHECK(view.selectedSize() == 70);         // the folder adds nothing

    // the selection follows the name through a new sort order
    view.selectName("c.txt");
    view.setSort({SortKey::Name, false});
    CHECK(view.at(view.currentRow()).name == "c.txt" && view.isSelected(view.currentRow()));

    // and through a refresh, unless the file has gone
    std::vector<Entry> fewer {fileEntry("dir", 0, true), fileEntry("a.txt", 10)};
    view.setEntries(fewer, {});
    CHECK(view.selectedCount() == 0 && view.currentRow() == -1);

    view.moveCurrent(99, false);
    CHECK(view.currentRow() == 1);
    view.moveCurrent(-5, true);
    CHECK(view.currentRow() == 0 && view.selectedCount() == 2);

    CHECK(view.findPrefix("A", 0) >= 0);
    CHECK(view.findPrefix("zzz", 0) == -1);

    view.clear();
    CHECK(view.count() == 0 && view.selectedCount() == 0);
    view.moveCurrent(1, false);               // must not crash on an empty list
    view.selectAll();
    CHECK(view.findPrefix("a", 0) == -1);
}

static void testTabs()
{
    TabManager tabs;
    tabs.open("/a", 0);
    CHECK(tabs.count() == 1 && tabs.current() == 0);
    tabs.open("/b", 1);
    tabs.open("/c", 2);
    tabs.setCurrent(1);

    tabs.open("/before", 0);
    CHECK(tabs.current() == 2 && tabs.at(2)->history.current() == "/b");

    tabs.move(2, 0);
    CHECK(tabs.current() == 0 && tabs.at(0)->history.current() == "/b");
    tabs.move(3, 0);
    CHECK(tabs.current() == 1);
    tabs.move(0, 3);
    CHECK(tabs.current() == 0);

    tabs.setCurrent(tabs.count() - 1);
    const std::string last = tabs.at(tabs.current())->history.current();
    tabs.close(tabs.count() - 1);
    CHECK(tabs.count() == 3 && tabs.current() == 2);
    CHECK(tabs.canReopen());
    const int place = tabs.reopenIndex();
    CHECK(place == 3);
    CHECK(tabs.reopen()->history.current() == last);
    CHECK(tabs.count() == 4 && !tabs.canReopen());

    tabs.setCurrent(2);
    tabs.close(0);
    CHECK(tabs.current() == 1);
}

static void testDirectory(const fs::path& root)
{
    const fs::path folder = root / "listing";
    fs::create_directories(folder / "sub");
    touch(folder / "file10.txt", "0123456789");
    touch(folder / "file2.txt");
    touch(folder / ".secret");
    fs::create_symlink(folder / "sub", folder / "good-link");
    fs::create_symlink(folder / "missing", folder / "bad-link");

    ListResult result = listDirectory(folder.string(), {});
    CHECK(result.ok);
    CHECK(result.disk.known);
    CHECK(result.entries.size() == 6);
    CHECK(result.entries[0].name == "good-link" && result.entries[0].symlink && result.entries[0].isDirectory());
    CHECK(result.entries[1].name == "sub");

    int order2 = -1, order10 = -1;
    bool sawBroken = false, sawHidden = false;
    for (int i = 0; i < static_cast<int>(result.entries.size()); ++i) {
        const Entry& e = result.entries[static_cast<std::size_t>(i)];
        if (e.name == "file2.txt") order2 = i;
        if (e.name == "file10.txt") { order10 = i; CHECK(e.size == 10); CHECK(e.path == (folder / "file10.txt").string()); }
        if (e.name == "bad-link") { sawBroken = e.brokenLink; CHECK(e.typeName == "Broken Link"); }
        if (e.name == ".secret") sawHidden = e.hidden;
    }
    CHECK(order2 >= 0 && order2 < order10);
    CHECK(sawBroken && sawHidden);

    const ListResult missing = listDirectory((folder / "nope").string(), {});
    CHECK(!missing.ok && missing.error == "This folder doesn't exist.");

    const ListResult notFolder = listDirectory((folder / "file2.txt").string(), {});
    CHECK(!notFolder.ok && notFolder.error == "This is not a folder.");

    if (geteuid() != 0) {                     // root ignores permissions
        const fs::path locked = root / "locked";
        fs::create_directories(locked);
        chmod(locked.c_str(), 0);
        const ListResult denied = listDirectory(locked.string(), {});
        CHECK(!denied.ok && denied.error == "You don't have permission to open this folder.");
        chmod(locked.c_str(), 0755);
    }

    const ListResult cancelled = listDirectory(folder.string(), {}, [] { return true; });
    CHECK(!cancelled.ok);

    CHECK(PathBar::subfolders(folder.string(), false).size() == 2);   // sub and good-link
    const auto matches = PathBar::suggestions(folder.string() + "/su", "/", false, 10);
    CHECK(matches.size() == 1 && matches[0].label == "sub");
    CHECK(PathBar::suggestions(folder.string() + "/", "/", false, 1).size() == 1);
}

static void testLister(const fs::path& root)
{
    const fs::path folder = root / "async";
    fs::create_directories(folder);
    touch(folder / "one");

    DirectoryLister lister;
    std::promise<ListResult> done;
    lister.start(folder.string(), {}, [&done](ListResult result) { done.set_value(std::move(result)); });
    auto future = done.get_future();
    CHECK(future.wait_for(std::chrono::seconds(5)) == std::future_status::ready);
    CHECK(future.get().entries.size() == 1);

    // only the last of several quick starts answers
    std::atomic<int> calls {0};
    std::atomic<int> lastAnswer {0};
    for (int i = 1; i <= 50; ++i)
        lister.start(folder.string(), {}, [&, i](ListResult) { ++calls; lastAnswer = i; });
    for (int i = 0; i < 500 && lastAnswer != 50; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(2));
    CHECK(lastAnswer == 50);
}

static void testWatcher(const fs::path& root)
{
    const fs::path folder = root / "watched";
    fs::create_directories(folder);

    std::atomic<int> changes {0};
    FolderWatcher watcher;
    watcher.watch(folder.string(), [&changes] { ++changes; });

    for (int i = 0; i < 5; ++i) touch(folder / ("burst" + std::to_string(i)));
    for (int i = 0; i < 300 && changes == 0; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(5));
    CHECK(changes >= 1);
    std::this_thread::sleep_for(std::chrono::milliseconds(400));
    CHECK(changes <= 2);                      // a burst is not reported file by file

    watcher.stop();
    const int before = changes;
    touch(folder / "after-stop");
    std::this_thread::sleep_for(std::chrono::milliseconds(400));
    CHECK(changes == before);

    watcher.watch((folder / "does-not-exist").string(), [] {});   // must not crash
    watcher.stop();
}

static void testTrash(const fs::path& root)
{
    setenv("XDG_DATA_HOME", (root / "data").c_str(), 1);     // never the real Trash

    const std::string files = Trash::filesDirectory();
    CHECK(files == (root / "data" / "Trash" / "files").string());
    CHECK(!PathBar::isDirectory(files));
    CHECK(Trash::ensureExists());
    CHECK(PathBar::isDirectory(files) && PathBar::isDirectory((root / "data" / "Trash" / "info").string()));
    CHECK(Trash::ensureExists());                            // a second time changes nothing

    struct stat info {};
    CHECK(stat((root / "data" / "Trash").c_str(), &info) == 0 && (info.st_mode & 0777) == 0700);

    // a disk's Trash is used only if it, its files and its info are real folders: a link could point anywhere,
    // for example into Home, and emptying that Trash would then delete what is there
    const fs::path disk = root / "disk", diskTrash = disk / (".Trash-" + std::to_string(getuid()));
    fs::create_directories(diskTrash / "files");
    CHECK(!Trash::isTrustworthy(diskTrash.string()));                 // no info folder
    fs::create_directories(diskTrash / "info");
    CHECK(Trash::isTrustworthy(diskTrash.string()));
    fs::create_directories(root / "victim");
    fs::remove(diskTrash / "files");
    fs::create_directory_symlink(root / "victim", diskTrash / "files");
    CHECK(!Trash::isTrustworthy(diskTrash.string()));                 // files is a link
    fs::remove_all(diskTrash);
    fs::create_directory_symlink(root / "victim", diskTrash);
    fs::create_directories(root / "victim" / "files");
    fs::create_directories(root / "victim" / "info");
    CHECK(!Trash::isTrustworthy(diskTrash.string()));                 // the Trash itself is a link
    fs::remove_all(disk);
    fs::remove_all(root / "victim");

    // restoring from a disk's Trash only goes to places on that disk, whatever its .trashinfo files say
    fs::create_directories(diskTrash / "files");
    fs::create_directories(diskTrash / "info");
    const auto diskTrashed = [&](const std::string& name, const std::string& recorded) {
        touch(diskTrash / "files" / name);
        std::ofstream(diskTrash / "info" / (name + ".trashinfo")) << "[Trash Info]\nPath=" << recorded << "\nDeletionDate=2026-01-01T00:00:00\n";
        return (diskTrash / "files" / name).string();
    };
    std::string restoredTo;
    CHECK(Trash::restore(diskTrashed("a", "sub/a"), &restoredTo).ok && restoredTo == (disk / "sub" / "a").string());
    CHECK(!Trash::restore(diskTrashed("b", "../outside/b")).ok && !fs::exists(root / "outside"));
    CHECK(!Trash::restore(diskTrashed("c", (root / "elsewhere" / "c").string())).ok && !fs::exists(root / "elsewhere"));
    fs::create_directories(root / "victim");
    fs::create_directory_symlink(root / "victim", disk / "link");
    CHECK(!Trash::restore(diskTrashed("d", "link/new/d")).ok && !fs::exists(root / "victim" / "new"));
    CHECK(fs::exists(diskTrash / "files" / "b"));                      // what was refused stays in the Trash
    fs::remove_all(disk);
    fs::remove_all(root / "victim");

    CHECK(PathBar::tabTitle(PathBar::kTrashLocation) == "Trash");
    CHECK(PathBar::split(PathBar::kTrashLocation).size() == 1);
    CHECK(PathBar::parent(PathBar::kTrashLocation) == PathBar::kTrashLocation);
    const auto places = Places::userPlaces();
    CHECK(places.back().kind == "trash" && places.back().path == PathBar::kTrashLocation);

    // into the Trash and back, with a name that needs encoding
    const fs::path work = root / "trash-work";
    fs::create_directories(work);
    const std::string file = (work / "my report 100%.txt").string();
    touch(file, "precious");
    std::string trashed;
    CHECK(Trash::moveToTrash(file, &trashed).ok);
    CHECK(!fs::exists(file) && fs::exists(trashed));

    const auto items = Trash::list();
    CHECK(items.size() == 1 && items[0].name == "my report 100%.txt" && items[0].originalPath == file);
    CHECK(items[0].deletedAt > 1000000000);
    CHECK(Trash::contains(trashed) && !Trash::contains(file));

    const ListResult listed = listDirectory(PathBar::kTrashLocation, {});
    CHECK(listed.ok && listed.entries.size() == 1);
    CHECK(listed.entries[0].name == "my report 100%.txt" && listed.entries[0].location == work.string());
    CHECK(listed.entries[0].path == trashed);

    CHECK(!Trash::moveToTrash(trashed).ok);                  // already there
    std::string back;
    CHECK(Trash::restore(trashed, &back).ok && back == file && fs::exists(file) && !fs::exists(trashed));
    CHECK(Trash::list().empty());

    // restoring never overwrites; and the same name twice gets two places
    CHECK(Trash::moveToTrash(file, &trashed).ok);
    touch(file, "newer");
    CHECK(!Trash::restore(trashed).ok && fs::exists(trashed));
    std::string second;
    CHECK(Trash::moveToTrash(file, &second).ok && second != trashed);
    CHECK(Trash::list().size() == 2);

    // a whole folder, restored after its parent was removed
    fs::create_directories(work / "gone" / "sub");
    touch(work / "gone" / "sub" / "x", "x");
    CHECK(Trash::moveToTrash((work / "gone" / "sub").string(), &trashed).ok);
    fs::remove_all(work / "gone");
    CHECK(Trash::restore(trashed).ok && fs::exists(work / "gone" / "sub" / "x"));

    CHECK(Trash::remove(second).ok && !fs::exists(second));
    touch(file, "still here");
    CHECK(!Trash::remove(file).ok && fs::exists(file));      // not in the Trash: refused
    CHECK(onlyTestTrash(root));
    if (!onlyTestTrash(root)) return;                        // never empty a real one
    CHECK(Trash::empty().ok && Trash::list().empty());
    CHECK(fs::exists(file));

    // protected folders
    CHECK(!Trash::moveToTrash("/").ok);
    CHECK(!Trash::moveToTrash("/usr").ok);
    CHECK(!Trash::moveToTrash(PathBar::homeDirectory()).ok);
}

static std::string rowValue(const std::vector<PropertySection>& sections, const std::string& title, const std::string& label)
{
    for (const PropertySection& section : sections)
        if (section.title == title)
            for (const PropertyRow& row : section.rows)
                if (row.label == label) return row.value;
    return "<missing>";
}

static std::string rowValue(const std::vector<PropertyRow>& rows, const std::string& label)
{
    return rowValue({{"x", rows}}, "x", label);
}

static void testHashing(const fs::path& root)
{
    CHECK(Hashing::hashText("MD5", "abc") == "900150983cd24fb0d6963f7d28e17f72");
    CHECK(Hashing::hashText("SHA-1", "abc") == "a9993e364706816aba3e25717850c26c9cd0d89d");
    CHECK(Hashing::hashText("SHA-256", "abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    CHECK(Hashing::hashText("SHA-512", "abc") == "ddaf35a193617abacc417349ae20413112e6fa4e89a97ea20a9eeee64b55d39a"
                                                 "2192992a274fc1a836ba3c23a3feebbd454d4423643ce80e2a9ac94fa54ca49f");
    CHECK(Hashing::hashText("BLAKE3", "abc") == "6437b3ac38465133ffb63b75273a8db548c558465d79db03fd359c6cd5bd9d85");
    CHECK(Hashing::hashText("MD5", "") == "d41d8cd98f00b204e9800998ecf8427e");
    CHECK(Hashing::hashText("SHA-256", std::string(1000, 'a')) == "41edece42d63e8d9bf515a9ba6932e1c20cbc9f5a5d134645adb5db1b9737ea3");
    CHECK(Hashing::hashText("SHA-512", std::string(200, 'a')) == Hashing::hashText("SHA-512", std::string(200, 'a')));

    const fs::path file = root / "hash-me";
    touch(file, "abc");
    std::uint64_t seen = 0;
    const auto results = Hashing::hashFile(file.string(), [&seen](std::uint64_t done, std::uint64_t) { seen = done; }, {});
    CHECK(results.size() == 5 && seen == 3);
    CHECK(results[2].name == "SHA-256" && results[2].value == Hashing::hashText("SHA-256", "abc"));
    CHECK(Hashing::hashFile(file.string(), {}, [] { return true; }).empty());
    CHECK(Hashing::hashFile((root / "missing").string(), {}, {}).empty());
}

static void testPermissions()
{
    CHECK(Permissions::modeText(S_IFREG | 0644) == "-rw-r--r--");
    CHECK(Permissions::modeText(S_IFDIR | 01777) == "drwxrwxrwt");
    CHECK(Permissions::modeText(S_IFREG | 04755) == "-rwsr-xr-x");
    CHECK(Permissions::octalText(S_IFDIR | 0755) == "0755");

    // version 2, then user::rw-, user 0:r--, group::r--, mask::r--, other::---
    const unsigned char acl[] = {2, 0, 0, 0,
                                 1, 0, 6, 0, 255, 255, 255, 255,
                                 2, 0, 4, 0, 0, 0, 0, 0,
                                 4, 0, 4, 0, 255, 255, 255, 255,
                                 16, 0, 4, 0, 255, 255, 255, 255,
                                 32, 0, 0, 0, 255, 255, 255, 255};
    const auto lines = Permissions::parseAcl(std::string(reinterpret_cast<const char*>(acl), sizeof acl));
    CHECK(lines.size() == 5 && lines[0] == "user::rw-" && lines[1] == "user:root:r--" && lines[4] == "other::---");

    // cap_net_raw (bit 13) permitted and effective, revision 2
    const unsigned char caps[] = {1, 0, 0, 2, 0, 32, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    CHECK(Permissions::parseCapabilities(std::string(reinterpret_cast<const char*>(caps), sizeof caps)) == "cap_net_raw=ep");
}

static void testProperties(const fs::path& root)
{
    const fs::path folder = root / "props";
    fs::create_directories(folder / "inner");
    touch(folder / "a.txt", "hello world\nsecond line\n");
    touch(folder / "inner" / ".hidden", "12345");
    fs::create_symlink("a.txt", folder / "link");
    fs::create_symlink("nothing", folder / "bad");
    fs::create_hard_link(folder / "a.txt", folder / "hard");
    chmod((folder / "a.txt").c_str(), 0640);

    const auto file = Properties::collect((folder / "a.txt").string());
    CHECK(rowValue(file, "General", "Name") == "a.txt");
    CHECK(rowValue(file, "General", "Size") == "24 bytes");
    CHECK(rowValue(file, "General", "Type") == "Text File");
    CHECK(rowValue(file, "Advanced", "Octal") == "0640");
    CHECK(rowValue(file, "Advanced", "Mode") == "-rw-r-----");
    CHECK(rowValue(file, "Permissions", "Octal") == "<missing>");
    CHECK(rowValue(file, "Permissions", "Others can") == "None");
    CHECK(rowValue(file, "Permissions", "Runs as owner") == "<missing>");     // shown only when on
    CHECK(rowValue(file, "Permissions", "Owner").find('(') == std::string::npos);
    CHECK(rowValue(file, "Advanced", "Hard links") == "2");
    CHECK(rowValue(file, "Disk", "Other names").find("1 other name") != std::string::npos);
    CHECK(rowValue(file, "Disk", "Filesystem") != "<missing>");
    CHECK(rowValue(file, "Disk", "Inode") == "<missing>" && rowValue(file, "Advanced", "Inode") != "<missing>");
    CHECK(rowValue(file, "General", "Modified").find('.') == std::string::npos);  // no nanoseconds
    CHECK(rowValue(file, "Advanced", "Full path") == (folder / "a.txt").string());
    CHECK(file.back().title == "Advanced");

    auto withContent = file;
    Properties::addContent(withContent, {{"MIME type", "text/plain"}, {"Lines", "2"}});
    CHECK(withContent.back().title == "Advanced" && withContent[withContent.size() - 2].title == "Content");
    CHECK(rowValue(withContent, "Content", "Lines") == "2" && rowValue(withContent, "Content", "MIME type") == "<missing>");
    CHECK(rowValue(withContent, "Advanced", "Content: MIME type") == "text/plain");

    fs::create_directories(root / "runnable");
    touch(root / "runnable" / "tool.AppImage", "\x7f" "ELF");
    const std::string tool = (root / "runnable" / "tool.AppImage").string();
    const auto modeOf = [](const std::string& path) { struct stat st {}; lstat(path.c_str(), &st); return st.st_mode & 07777; };
    chmod(tool.c_str(), 0640);
    CHECK(!Permissions::isExecutable(modeOf(tool)));
    CHECK(Permissions::setExecutable(tool, true) && modeOf(tool) == 0750);      // only those who may read it may run it
    CHECK(Permissions::isExecutable(modeOf(tool)));
    CHECK(Permissions::setExecutable(tool, false) && modeOf(tool) == 0640);
    CHECK(!Permissions::setExecutable((folder / "inner").string(), true));      // files only
    CHECK(!Permissions::setExecutable((folder / "link").string(), true));       // never through a link
    CHECK(modeOf((folder / "a.txt").string()) == 0640);

    CHECK(!DesktopApps::isRunnableProgram(tool));                                // not allowed to run yet
    fs::copy_file("/usr/bin/true", root / "runnable" / "real.AppImage");
    const std::string real = (root / "runnable" / "real.AppImage").string();
    CHECK(DesktopApps::isRunnableProgram(real));
    CHECK(DesktopApps::run(real));
    touch(root / "runnable" / "script.sh", "#!/bin/sh\nexit 0\n");
    chmod((root / "runnable" / "script.sh").c_str(), 0755);
    CHECK(!DesktopApps::isRunnableProgram((root / "runnable" / "script.sh").string()));   // scripts open in an editor
    CHECK(!DesktopApps::isRunnableProgram((root / "runnable").string()));

    const auto link = Properties::collect((folder / "link").string());
    CHECK(rowValue(link, "Link", "Points to") == "a.txt");
    CHECK(rowValue(link, "Link", "Status") == "Working");
    CHECK(rowValue(link, "Link", "Final target") == fs::canonical(folder / "a.txt").string());
    CHECK(rowValue(Properties::collect((folder / "bad").string()), "Link", "Status").rfind("Broken", 0) == 0);

    CHECK(rowValue(Properties::collect((folder / "gone").string()), "General", "Error") != "<missing>");

    const auto selection = Properties::collectSelection({(folder / "a.txt").string(), (folder / "inner").string()});
    CHECK(rowValue(selection, "General", "Files") == "1" && rowValue(selection, "General", "Folders") == "1");
    CHECK(rowValue(selection, "General", "Location") == folder.string());
    CHECK(rowValue(selection, "Advanced", "Mode").rfind("Mixed", 0) == 0);
    CHECK(rowValue(selection, "General", "Links") == "<missing>");          // zero counts are left out

    const FolderScan scan = scanFolder(folder.string(), {}, {});
    CHECK(scan.finished && scan.files == 3 && scan.folders == 1 && scan.links == 2 && scan.hidden == 1);
    CHECK(scan.totalSize == 53 && scan.largest.size() == 3 && scan.largest[0].first == 24);
    CHECK(!scanFolder(folder.string(), {}, [] { return true; }).finished);

    // a folder's Size is everything inside it, not the folder entry itself
    auto inner = Properties::collect((folder / "inner").string());
    CHECK(rowValue(inner, "General", "Size") == "Counting…");
    Properties::applyTotals(inner, scanFolder((folder / "inner").string(), {}, {}));
    CHECK(rowValue(inner, "General", "Size") == "5 bytes");

    // several items: files counted, folders walked into, the hard link counted once on disk
    const FolderScan items = scanItems({(folder / "a.txt").string(), (folder / "inner").string(),
                                        (folder / "link").string()}, {}, {});
    CHECK(items.finished && items.files == 2 && items.folders == 1 && items.links == 1 && items.totalSize == 29);
    auto both = Properties::collectSelection({(folder / "a.txt").string(), (folder / "inner").string()});
    Properties::applyTotals(both, items);
    CHECK(rowValue(both, "General", "Size") == "29 bytes");
}

static void testContent(const fs::path& root)
{
    const fs::path text = root / "t.txt";
    touch(text, "one two\r\nthree\n");
    const auto rows = ContentInfo::text(text.string());
    CHECK(rowValue(rows, "Lines") == "2" && rowValue(rows, "Words") == "3");
    CHECK(rowValue(rows, "Line endings") == "LF (1), CRLF (1)");

    // a 2 by 3 PNG: only its header matters here
    std::string png("\x89PNG\r\n\x1a\n\0\0\0\rIHDR\0\0\0\2\0\0\0\3\x08\x06\0\0\0", 33);
    touch(root / "p.png", png);
    CHECK(rowValue(ContentInfo::image((root / "p.png").string()), "Dimensions") == "2 × 3 pixels");

    const auto self = ContentInfo::elf("/proc/self/exe");
    CHECK(rowValue(self, "Architecture") == "x86-64");
    CHECK(rowValue(self, "Interpreter").find("ld-linux") != std::string::npos);
    CHECK(rowValue(self, "Linking") == "Dynamic");
}

static void testProcess()
{
    CHECK(!Process::findProgram("sh").empty());
    CHECK(Process::findProgram("no-such-program-here").empty());
    const auto echo = Process::run({"sh", "-c", "printf hello; printf oops >&2; exit 3"});
    CHECK(echo.started && echo.exitCode == 3 && echo.output == "hello" && echo.errors == "oops");
    CHECK(Process::run({"cat"}, {}, "piped").output == "piped");
    CHECK(!Process::run({"no-such-program-here"}).started);
    const auto stopped = Process::run({"sleep", "30"}, [] { return true; });
    CHECK(stopped.cancelled);
    CHECK(!Process::startDetached({"no-such-program-here"}));
    CHECK(Process::startDetached({"true"}));
}

static std::string contentOf(const fs::path& path)
{
    std::ifstream file(path);
    return std::string(std::istreambuf_iterator<char>(file), {});
}

static Transfer::Events answering(ConflictChoice choice, int* asked = nullptr)
{
    Transfer::Events events;
    events.conflict = [choice, asked](const std::string&, const std::string&) {
        if (asked) ++*asked;
        return ConflictAnswer {choice, false};
    };
    return events;
}

static void testFileOps(const fs::path& root)
{
    const fs::path work = root / "ops";
    fs::create_directories(work);
    const std::string base = work.string();

    CHECK(FileOps::createFolder(base + "/new").ok);
    CHECK(!FileOps::createFolder(base + "/new").ok);
    CHECK(FileOps::createFile(base + "/a.txt").ok);
    touch(work / "a.txt", "keep me");
    CHECK(!FileOps::createFile(base + "/a.txt").ok);
    CHECK(contentOf(work / "a.txt") == "keep me");

    touch(work / "b.txt", "other");
    CHECK(!FileOps::rename(base + "/a.txt", base + "/b.txt").ok);      // never overwrites
    CHECK(contentOf(work / "b.txt") == "other" && contentOf(work / "a.txt") == "keep me");
    CHECK(FileOps::rename(base + "/a.txt", base + "/c.txt").ok && fs::exists(work / "c.txt"));

    CHECK(FileOps::uniquePath(base + "/free.txt") == base + "/free.txt");
    CHECK(FileOps::uniquePath(base + "/c.txt") == base + "/c (2).txt");
    touch(work / "d.tar.gz");
    CHECK(FileOps::uniquePath(base + "/d.tar.gz") == base + "/d (2).tar.gz");
    touch(work / ".hidden");
    CHECK(FileOps::uniquePath(base + "/.hidden") == base + "/.hidden (2)");

    CHECK(!FileOps::nameProblem("").empty() && !FileOps::nameProblem("a/b").empty() && !FileOps::nameProblem("..").empty());
    CHECK(FileOps::nameProblem("fine name.txt").empty());

    CHECK(FileOps::isProtected("/") && FileOps::isProtected("/usr") && FileOps::isProtected("/usr/") && FileOps::isProtected("/home"));
    CHECK(FileOps::isProtected(PathBar::homeDirectory()));
    CHECK(!FileOps::isProtected(PathBar::homeDirectory() + "/Music"));
    CHECK(!FileOps::removeTree("/", {}).ok);

    // removeTree deletes a link, never what it points to
    const fs::path outside = root / "outside";
    fs::create_directories(outside);
    touch(outside / "safe", "safe");
    fs::create_directories(work / "tree" / "deep");
    touch(work / "tree" / "deep" / "f", "x");
    fs::create_directory_symlink(outside, work / "tree" / "link");
    CHECK(FileOps::removeTree((work / "tree").string(), {}).ok);
    CHECK(!fs::exists(work / "tree") && contentOf(outside / "safe") == "safe");

    fs::create_directories(work / "stop");
    touch(work / "stop" / "f");
    CHECK(!FileOps::removeTree((work / "stop").string(), [] { return true; }).ok);
    CHECK(fs::exists(work / "stop" / "f"));

    fs::create_directory_symlink(outside, work / "dirlink");
    CHECK(FileOps::removeTree((work / "dirlink").string(), {}).ok);
    CHECK(contentOf(outside / "safe") == "safe" && !fs::is_symlink(work / "dirlink"));
}

static void noPartFiles(const fs::path& folder)
{
    for (const auto& item : fs::recursive_directory_iterator(folder))
        CHECK(item.path().filename().string().rfind(".chaoticfiles-part", 0) != 0);
}

static void testTimeLeft()
{
    // nothing until two seconds have gone by, then what is left at the speed so far
    TimeLeft steady;
    CHECK(!steady.update(0, 0, 100'000));
    CHECK(!steady.update(1000, 10'000, 100'000));
    CHECK(steady.update(2000, 20'000, 100'000) == 8u);              // 10 kB a second, 80 kB to go
    CHECK(steady.update(3000, 30'000, 100'000) == 7u);
    CHECK(!steady.update(10'000, 100'000, 100'000));                 // finished: no guess

    // time spent paused does not count, so the guess stays the same afterwards
    TimeLeft paused;
    paused.update(0, 0, 100'000);
    paused.update(1000, 10'000, 100'000);
    CHECK(paused.update(2000, 20'000, 100'000) == 8u);
    paused.skip(60'000);
    CHECK(paused.update(63'000, 30'000, 100'000) == 7u);
    TimeLeft notSkipped;                                             // the same without skip: far too slow
    notSkipped.update(0, 0, 100'000);
    notSkipped.update(1000, 10'000, 100'000);
    notSkipped.update(2000, 20'000, 100'000);
    CHECK(notSkipped.update(63'000, 30'000, 100'000) > 7u);

    // a sudden change of speed moves the guess only part of the way
    TimeLeft changing;
    changing.update(0, 0, 1'000'000);
    changing.update(1000, 10'000, 1'000'000);
    changing.update(2000, 20'000, 1'000'000);
    const auto before = changing.update(2500, 25'000, 1'000'000);
    const auto after = changing.update(3000, 120'000, 1'000'000);   // 100 kB in the last second
    CHECK(before && after && *after < *before);
    CHECK(*after > 880'000 / 100'000);                               // but not as low as the new speed alone

    // a copy that stalls from the start has no guess
    TimeLeft stalled;
    stalled.update(0, 0, 100);
    stalled.update(1500, 0, 100);
    CHECK(!stalled.update(3000, 0, 100));

    // the words
    CHECK(Format::timeLeft(0) == "A few seconds left" && Format::timeLeft(9) == "A few seconds left");
    CHECK(Format::timeLeft(10) == "About 10 seconds left" && Format::timeLeft(23) == "About 25 seconds left");
    CHECK(Format::timeLeft(54) == "About 55 seconds left" && Format::timeLeft(55) == "About 1 min left");
    CHECK(Format::timeLeft(150) == "About 3 min left" && Format::timeLeft(3569) == "About 59 min left");
    CHECK(Format::timeLeft(3600) == "About 1 h left" && Format::timeLeft(3600 + 25 * 60) == "About 1 h 25 min left");
    CHECK(Format::copyProgress(1024, 2048, 150, "a.mkv") == "1.0 KiB of 2.0 KiB  a.mkv  About 3 min left");
    CHECK(Format::copyProgress(1024, 2048, std::nullopt, "a.mkv") == "1.0 KiB of 2.0 KiB  a.mkv");
}

static void testTransfer(const fs::path& root)
{
    const fs::path from = root / "from", to = root / "to";
    const auto reset = [&] {
        fs::remove_all(from);
        fs::remove_all(to);
        fs::create_directories(from / "folder" / "inner");
        fs::create_directories(to);
        touch(from / "file.txt", "hello");
        touch(from / "folder" / "inner" / "deep.txt", "deep");
        fs::create_symlink("file.txt", from / "link");
        chmod((from / "file.txt").c_str(), 0640);
    };
    const auto item = [&](const char* name) { return (from / name).string(); };
    const std::string dest = to.string();

    // copy keeps content, mode, time, links as links
    reset();
    Transfer copy(TransferKind::Copy, {item("file.txt"), item("folder"), item("link")}, dest, {});
    TransferResult result = copy.run();
    CHECK(result.errors.empty() && result.done.size() == 3);
    CHECK(contentOf(to / "file.txt") == "hello" && contentOf(to / "folder" / "inner" / "deep.txt") == "deep");
    CHECK((fs::status(to / "file.txt").permissions() & fs::perms::others_read) == fs::perms::none);
    CHECK(fs::last_write_time(to / "file.txt") == fs::last_write_time(from / "file.txt"));
    CHECK(fs::is_symlink(to / "link") && fs::read_symlink(to / "link") == "file.txt");
    CHECK(fs::exists(from / "file.txt"));
    noPartFiles(to);

    // the same, with progress reported to the end
    reset();
    std::uint64_t lastDone = 0, total = 0;
    bool guessed = false;
    Transfer::Events counting;
    counting.progress = [&](const TransferProgress& p) { lastDone = p.bytesDone; total = p.bytesTotal; guessed = guessed || p.secondsLeft; };
    Transfer counted(TransferKind::Copy, {item("folder")}, dest, counting);
    counted.run();
    CHECK(total == 4 && lastDone == 4);
    CHECK(!guessed);                                                     // too quick for a guess

    // conflicts: skip leaves the old file, overwrite replaces it, keep both makes a second
    reset();
    touch(to / "file.txt", "old");
    int asked = 0;
    Transfer skip(TransferKind::Copy, {item("file.txt")}, dest, answering(ConflictChoice::Skip, &asked));
    result = skip.run();
    CHECK(asked == 1 && result.skipped == 1 && contentOf(to / "file.txt") == "old");

    Transfer keep(TransferKind::Copy, {item("file.txt")}, dest, answering(ConflictChoice::KeepBoth));
    keep.run();
    CHECK(contentOf(to / "file.txt") == "old" && contentOf(to / "file (2).txt") == "hello");

    Transfer over(TransferKind::Copy, {item("file.txt")}, dest, answering(ConflictChoice::Overwrite));
    over.run();
    CHECK(contentOf(to / "file.txt") == "hello");

    touch(to / "file.txt", "old");
    Transfer stop(TransferKind::Copy, {item("file.txt")}, dest, answering(ConflictChoice::Cancel));
    result = stop.run();
    CHECK(result.cancelled && contentOf(to / "file.txt") == "old");

    // no way to answer counts as cancel, never as overwrite
    Transfer silent(TransferKind::Copy, {item("file.txt")}, dest, {});
    silent.run();
    CHECK(contentOf(to / "file.txt") == "old");

    // a file can't replace a folder or the other way round
    reset();
    fs::create_directories(to / "file.txt");
    touch(to / "file.txt" / "inside", "safe");
    Transfer clash(TransferKind::Copy, {item("file.txt")}, dest, answering(ConflictChoice::Overwrite));
    result = clash.run();
    CHECK(!result.errors.empty() && contentOf(to / "file.txt" / "inside") == "safe");

    // folders merge
    reset();
    fs::create_directories(to / "folder" / "inner");
    touch(to / "folder" / "mine.txt", "mine");
    touch(to / "folder" / "inner" / "deep.txt", "old deep");
    Transfer merge(TransferKind::Copy, {item("folder")}, dest, answering(ConflictChoice::Skip));
    result = merge.run();
    CHECK(contentOf(to / "folder" / "mine.txt") == "mine" && contentOf(to / "folder" / "inner" / "deep.txt") == "old deep");
    CHECK(result.done.empty());                           // the folder was already there: undo must leave it alone

    fs::remove(to / "folder" / "inner" / "deep.txt");
    Transfer cleanMerge(TransferKind::Copy, {item("folder")}, dest, {});
    result = cleanMerge.run();
    CHECK(result.done.empty() && result.merged == 1 && contentOf(to / "folder" / "inner" / "deep.txt") == "deep");

    // a move: instant on one disk, and the source goes
    reset();
    Transfer move(TransferKind::Move, {item("file.txt"), item("folder")}, dest, {});
    result = move.run();
    CHECK(result.errors.empty() && result.done.size() == 2);
    CHECK(!fs::exists(from / "file.txt") && !fs::exists(from / "folder"));
    CHECK(contentOf(to / "folder" / "inner" / "deep.txt") == "deep");

    // a move that skips a conflicting file keeps that file and its folder
    reset();
    fs::create_directories(to / "folder" / "inner");
    touch(to / "folder" / "inner" / "deep.txt", "old");
    Transfer partial(TransferKind::Move, {item("folder")}, dest, answering(ConflictChoice::Skip));
    partial.run();
    CHECK(contentOf(from / "folder" / "inner" / "deep.txt") == "deep" && contentOf(to / "folder" / "inner" / "deep.txt") == "old");

    // a folder into itself is refused, and nothing changes
    reset();
    Transfer self(TransferKind::Copy, {item("folder")}, (from / "folder" / "inner").string(), {});
    result = self.run();
    CHECK(result.errors.size() == 1 && !fs::exists(from / "folder" / "inner" / "folder"));
    Transfer selfMove(TransferKind::Move, {item("folder")}, item("folder"), {});
    CHECK(selfMove.run().errors.size() == 1 && fs::exists(from / "folder" / "inner"));

    // pasting into the same folder: a copy gets a new name, a move does nothing
    reset();
    Transfer twin(TransferKind::Copy, {item("file.txt")}, from.string(), {});
    twin.run();
    CHECK(contentOf(from / "file (2).txt") == "hello");
    Transfer still(TransferKind::Move, {item("file.txt")}, from.string(), {});
    still.run();
    CHECK(contentOf(from / "file.txt") == "hello");

    // a missing destination
    Transfer lost(TransferKind::Copy, {item("file.txt")}, (root / "nowhere").string(), {});
    CHECK(!lost.run().errors.empty());

    // cancelling leaves no half file; a big enough file to be stopped part way
    reset();
    touch(from / "big", std::string(8 * 1024 * 1024, 'x'));
    Transfer::Events cancelling;
    Transfer* running = nullptr;
    cancelling.progress = [&running](const TransferProgress&) { if (running) running->cancel(); };
    Transfer stopped(TransferKind::Copy, {item("big"), item("file.txt")}, dest, cancelling);
    running = &stopped;
    result = stopped.run();
    CHECK(result.cancelled);
    noPartFiles(to);
    CHECK(fs::exists(from / "big"));

    // pause holds the work back until resumed
    reset();
    Transfer paused(TransferKind::Copy, {item("file.txt")}, dest, {});
    paused.setPaused(true);
    std::atomic<bool> finished {false};
    std::thread worker([&] { paused.run(); finished = true; });
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    CHECK(!finished);
    paused.setPaused(false);
    worker.join();
    CHECK(contentOf(to / "file.txt") == "hello");

    // across disks a move is copy then delete: /dev/shm and the test folder may differ
    if (fs::exists("/dev/shm") && !FileOps::onSameDevice("/dev/shm", root.string())) {
        char pattern[] = "/dev/shm/chaoticfiles-tests-XXXXXX";
        if (const char* made = mkdtemp(pattern)) {
            reset();
            Transfer across(TransferKind::Move, {item("folder"), item("link")}, made, {});
            result = across.run();
            CHECK(result.errors.empty());
            CHECK(!fs::exists(from / "folder") && contentOf(fs::path(made) / "folder" / "inner" / "deep.txt") == "deep");
            CHECK(fs::is_symlink(fs::path(made) / "link"));
            fs::remove_all(made);
        }
    }
}

static void testUndo()
{
    UndoStack stack;
    CHECK(!stack.canUndo());
    stack.push({UndoStep::Kind::Renamed, {{"/a", "/b"}}, "Rename"});
    stack.push({UndoStep::Kind::Moved, {{"/c", "/d"}}, "Move"});
    CHECK(stack.canUndo() && stack.nextDescription() == "Move");
    CHECK(stack.take().kind == UndoStep::Kind::Moved);
    CHECK(stack.take().pairs[0].second == "/b" && !stack.canUndo());
}

static void testArchives(const fs::path& root)
{
    CHECK(Archiver::isArchive("a.tar.gz") && Archiver::isArchive("A.ZIP") && !Archiver::isArchive("a.txt"));
    CHECK(Archiver::withoutExtension("photos.tar.gz") == "photos" && Archiver::withoutExtension("a.zip") == "a");

    const fs::path work = root / "archive";
    fs::create_directories(work / "stuff");
    touch(work / "stuff" / "a b.txt", "inside");
    touch(work / "-dash.txt", "tricky name");
    const std::vector<std::string> items = {(work / "stuff").string(), (work / "-dash.txt").string()};

    for (const char* kind : {"out.tar.gz", "out.tar.xz", "out.zip", "out.7z"}) {
        const fs::path archive = work / kind;
        const Outcome made = Archiver::compress(items, archive.string(), {});
        if (!made.ok) std::printf("  %s: %s\n", kind, made.error.c_str());
        CHECK(made.ok && fs::exists(archive));
        const fs::path out = work / (std::string("x-") + kind);
        fs::create_directories(out);
        const Outcome opened = Archiver::extract(archive.string(), out.string(), {});
        if (!opened.ok) std::printf("  %s: %s\n", kind, opened.error.c_str());
        CHECK(opened.ok && contentOf(out / "stuff" / "a b.txt") == "inside" && contentOf(out / "-dash.txt") == "tricky name");
    }
    CHECK(!Archiver::compress(items, (work / "out.rar").string(), {}).ok);

    touch(work / "fake.zip", "not an archive");
    fs::create_directories(work / "fake-out");
    CHECK(!Archiver::extract((work / "fake.zip").string(), (work / "fake-out").string(), {}).ok);

    const auto info = ContentInfo::archive((work / "out.zip").string(), "application/zip", {});
    CHECK(rowValue(info, "Files inside") == "2" && rowValue(info, "Folders inside") == "1");
    const auto tarInfo = ContentInfo::archive((work / "out.tar.gz").string(), "application/gzip", {});
    CHECK(rowValue(tarInfo, "Files inside") == "2" && rowValue(tarInfo, "Folders inside") == "1");
}

static void testApps()
{
    const DesktopApp app = DesktopApps::parse("x.desktop",
        "[Desktop Entry]\nName=Viewer\nType=Application\nExec=\"/opt/my app/view\" --new %U\nMimeType=image/png;text/plain;\n"
        "[Desktop Action Other]\nName=Wrong\nExec=wrong\n");
    CHECK(app.name == "Viewer" && app.exec == "\"/opt/my app/view\" --new %U" && app.mimeTypes.size() == 2);

    const auto command = DesktopApps::commandFor(app.exec, {"/tmp/a b.png", "/tmp/c.png"});
    CHECK(command.size() == 4 && command[0] == "/opt/my app/view" && command[1] == "--new");
    CHECK(command[2] == "file:///tmp/a%20b.png");

    const auto single = DesktopApps::commandFor("mpv %f --title=%c", {"/tmp/x; rm -rf y", "/tmp/z"});
    CHECK(single.size() == 3 && single[1] == "/tmp/x; rm -rf y");
    CHECK(DesktopApps::commandFor("edit", {"/f"}).back() == "/f");

    const DesktopApp quiet = DesktopApps::parse("h.desktop", "[Desktop Entry]\nName=H\nType=Application\nExec=h\nNoDisplay=true\n");
    CHECK(quiet.noDisplay && quiet.exec == "h");                    // kept: it only stays out of menus
    CHECK(DesktopApps::parse("g.desktop", "[Desktop Entry]\nName=G\nType=Application\nExec=g\nHidden=true\n").exec.empty());

    CHECK(DesktopApps::parse("i.desktop", "[Desktop Entry]\nName=I\nType=Application\nExec=i\nIcon=org.app.Icon\n").icon == "org.app.Icon");

    CHECK(fileTypeLabel("text/plain") == "Plain Text");
    CHECK(fileTypeLabel("audio/x-flac") == "FLAC");
    CHECK(fileTypeLabel("application/x-unknown") == "application/x-unknown");
    for (const FileTypeGroup& group : fileTypeGroups())
        for (const FileTypeChoice& type : group.types) CHECK(!type.label.empty() && !type.mimeTypes.empty());
}

// xdg-mime reads and writes under these folders, so the real settings of whoever runs the tests stay untouched
static void testDropTargets()
{
    CHECK(FileOps::alreadyIn("/a/b", "/a"));
    CHECK(FileOps::alreadyIn("/a/b", "/a/b"));
    CHECK(!FileOps::alreadyIn("/a/b", "/a/c"));
    CHECK(!FileOps::alreadyIn("/a/b/c", "/a"));
    CHECK(FileOps::alreadyIn("/a", "/"));
}

static void testDefaultApps(const fs::path& root)
{
    if (Process::findProgram("xdg-mime").empty()) return;
    const fs::path work = root / "defaults";
    fs::create_directories(work / "config" / "gtk-3.0");
    fs::create_directories(work / "data" / "applications");
    touch(work / "data" / "applications" / "player.desktop",
          "[Desktop Entry]\nName=Player\nType=Application\nExec=/bin/sh %f\nIcon=player\nMimeType=audio/mpeg;audio/flac;\n");
    touch(work / "data" / "applications" / "other.desktop",
          "[Desktop Entry]\nName=Other\nType=Application\nExec=/bin/sh %f\nMimeType=video/mp4;\n");

    const std::string oldConfig = std::getenv("XDG_CONFIG_HOME") ? std::getenv("XDG_CONFIG_HOME") : "";
    const std::string oldData = std::getenv("XDG_DATA_HOME") ? std::getenv("XDG_DATA_HOME") : "";
    const bool hadConfig = std::getenv("XDG_CONFIG_HOME") != nullptr, hadData = std::getenv("XDG_DATA_HOME") != nullptr;
    setenv("XDG_CONFIG_HOME", (work / "config").c_str(), 1);
    setenv("XDG_DATA_HOME", (work / "data").c_str(), 1);

    CHECK(DesktopApps::setDefault("player.desktop", {"audio/mpeg", "audio/flac"}));
    CHECK(DesktopApps::setDefault("other.desktop", {"video/mp4"}));
    CHECK(!DesktopApps::setDefault("player.desktop", {}));
    CHECK(fs::exists(work / "config" / "mimeapps.list"));
    CHECK(DesktopApps::defaultFor("audio/flac") == "player.desktop");

    const auto many = DesktopApps::defaultsFor({"audio/mpeg", "video/mp4", "audio/flac"});
    CHECK(many.size() == 3 && many[0] == "player.desktop" && many[1] == "other.desktop" && many[2] == "player.desktop");
    CHECK(DesktopApps::defaultsFor({}).empty());

    const auto apps = DesktopApps::forMimeTypes({"audio/mpeg", "video/mp4"});
    CHECK(apps.size() >= 2 && apps[0].id == "player.desktop");       // the default of the first type leads

    // ---- this app's own list: the system's file is copied once and never changed
    touch(work / "config" / "mimeapps.list", "[Added Associations]\ntext/plain=other.desktop;\n\n[Default Applications]\n"
                                              "audio/mpeg=player.desktop\nvideo/mp4=gone.desktop;other.desktop;\n");
    const auto readAll = [](const fs::path& path) { std::ifstream file(path); return std::string(std::istreambuf_iterator<char>(file), {}); };
    const std::string systemList = readAll(work / "config" / "mimeapps.list");
    CHECK(LocalDefaults::filePath() == (work / "config" / "ChaoticFiles" / "mimeapps.list").string());
    CHECK(LocalDefaults::seed());
    CHECK(readAll(LocalDefaults::filePath()) == systemList);
    touch(LocalDefaults::filePath(), readAll(LocalDefaults::filePath()) + "# mine\n");
    CHECK(!LocalDefaults::seed());                               // a second run leaves the copy alone
    CHECK(readAll(LocalDefaults::filePath()).find("# mine") != std::string::npos);
    CHECK(LocalDefaults::appsFor("video/mp4").size() == 2 && LocalDefaults::appsFor("video/mp4")[1] == "other.desktop");
    CHECK(LocalDefaults::appsFor("text/plain").empty());         // that line is in another section

    DesktopApps::keepDefaultsLocal(true);
    CHECK(DesktopApps::defaultFor("video/mp4") == "other.desktop");   // skips the app that is gone
    CHECK(DesktopApps::setDefault("other.desktop", {"audio/mpeg", "audio/flac"}));
    CHECK(DesktopApps::defaultFor("audio/mpeg") == "other.desktop");
    CHECK(DesktopApps::defaultFor("audio/flac") == "other.desktop");
    CHECK(readAll(work / "config" / "mimeapps.list") == systemList);  // the system's list is exactly as it was
    CHECK(readAll(LocalDefaults::filePath()).find("[Added Associations]") != std::string::npos);
    CHECK(LocalDefaults::appsFor("audio/mpeg").size() == 1);          // replaced, not added beside the old one

    fs::remove(LocalDefaults::filePath());
    CHECK(LocalDefaults::set("player.desktop", {"audio/ogg"}));       // the list was deleted: it starts again
    CHECK(LocalDefaults::appsFor("audio/ogg").size() == 1);
    CHECK(DesktopApps::defaultFor("audio/mpeg") == "player.desktop"); // a type it doesn't name follows the system
    DesktopApps::keepDefaultsLocal(false);
    CHECK(DesktopApps::defaultFor("audio/ogg") != "player.desktop");

    touch(work / "note.txt", "plain words\n");
    CHECK(DesktopApps::openingType((work / "note.txt").string()) == "text/plain");

    // ---- apps mimeapps.list adds or takes away, and apps kept out of menus
    const fs::path appsDir = work / "data" / "applications";
    touch(appsDir / "cf-loader.desktop", "[Desktop Entry]\nName=Loader\nType=Application\nExec=/bin/sh %f\nNoDisplay=true\n");
    touch(appsDir / "cf-viewer.desktop", "[Desktop Entry]\nName=Viewer\nType=Application\nExec=/bin/sh %f\nMimeType=application/x-cftest;\n");
    touch(appsDir / "cf-viewer-twin.desktop", "[Desktop Entry]\nName=Viewer\nType=Application\nExec=/bin/sh %f\nNoDisplay=true\nMimeType=application/x-cftest;\n");
    touch(appsDir / "cf-helper.desktop", "[Desktop Entry]\nName=Helper\nType=Application\nExec=/bin/sh %f\nNoDisplay=true\nMimeType=application/x-cftest;\n");
    touch(appsDir / "cf-unwanted.desktop", "[Desktop Entry]\nName=Unwanted\nType=Application\nExec=/bin/sh %f\nMimeType=application/x-cftest;\n");
    touch(work / "config" / "mimeapps.list", "[Added Associations]\napplication/x-cftest=cf-loader.desktop;\n\n"
                                              "[Removed Associations]\napplication/x-cftest=cf-unwanted.desktop;\n");
    touch(appsDir / "mimeapps.list", "[Added Associations]\napplication/x-cftest=cf-unwanted.desktop;\n");   // the user's list takes it back
    const auto names = [](const std::vector<DesktopApp>& list) { std::vector<std::string> ids; for (const auto& a : list) ids.push_back(a.id); return ids; };
    const auto listedApps = names(DesktopApps::forMimeType("application/x-cftest"));
    const auto at = [&listedApps](const std::string& id) { return std::find(listedApps.begin(), listedApps.end(), id) - listedApps.begin(); };
    const std::string chosen = DesktopApps::defaultFor("application/x-cftest");
    CHECK(!listedApps.empty() && (chosen.empty() || listedApps.front() == chosen));
    CHECK(at("cf-loader.desktop") == (chosen.empty() || chosen == "cf-loader.desktop" ? 0 : 1));   // added: right after the default, though NoDisplay
    CHECK(at("cf-viewer.desktop") < static_cast<long>(listedApps.size()));
    CHECK(at("cf-helper.desktop") < static_cast<long>(listedApps.size()));         // NoDisplay with the type is offered
    CHECK(at("cf-viewer-twin.desktop") == static_cast<long>(listedApps.size()));   // a NoDisplay twin is not shown twice
    CHECK(at("cf-unwanted.desktop") == static_cast<long>(listedApps.size()));      // removed
    const auto menu = names(DesktopApps::all());
    CHECK(std::find(menu.begin(), menu.end(), "cf-loader.desktop") == menu.end());  // still out of the app pickers
    fs::remove(appsDir / "mimeapps.list");

    touch(work / "config" / "gtk-3.0" / "settings.ini", "[Settings]\ngtk-theme-name=X\ngtk-icon-theme-name = \"breeze\"\n");
    CHECK(DesktopApps::iconThemeName() == "breeze");

    if (hadConfig) setenv("XDG_CONFIG_HOME", oldConfig.c_str(), 1);
    else unsetenv("XDG_CONFIG_HOME");
    if (hadData) setenv("XDG_DATA_HOME", oldData.c_str(), 1);
    else unsetenv("XDG_DATA_HOME");
}

static void testFolderViews(const fs::path& root)
{
    const fs::path work = root / "folderviews";
    fs::create_directories(work);
    const std::string oldConfig = std::getenv("XDG_CONFIG_HOME") ? std::getenv("XDG_CONFIG_HOME") : "";
    const bool hadConfig = std::getenv("XDG_CONFIG_HOME") != nullptr;
    setenv("XDG_CONFIG_HOME", work.c_str(), 1);

    CHECK(FolderViews::filePath() == (work / "ChaoticFiles" / "folder-views").string());
    CHECK(!FolderViews::find("/a"));                                     // no file yet

    // a folder with no view of its own gets the fallback, one with a view gets its own
    const FolderViewChoice fallback {ViewMode::Details, 96, {SortKey::Name, true}};
    const FolderViewChoice pictures {ViewMode::Grid, 160, {SortKey::Modified, false}};
    CHECK(FolderViews::viewFor("/home/me/Pictures", fallback) == fallback);
    CHECK(FolderViews::remember("/home/me/Pictures", pictures));
    CHECK(FolderViews::viewFor("/home/me/Pictures", fallback) == pictures);
    CHECK(FolderViews::viewFor("/home/me/Pictures/2026", fallback) == fallback);   // not passed on to subfolders
    CHECK(FolderViews::viewFor("/home/me", fallback) == fallback);

    // a change replaces the line, and other folders keep theirs
    const FolderViewChoice downloads {ViewMode::Details, 96, {SortKey::Size, false}};
    CHECK(FolderViews::remember("/home/me/Downloads", downloads));
    const FolderViewChoice smaller {ViewMode::Grid, 64, {SortKey::Type, true}};
    CHECK(FolderViews::remember("/home/me/Pictures", smaller));
    CHECK(FolderViews::find("/home/me/Pictures") == smaller);
    CHECK(FolderViews::find("/home/me/Downloads") == downloads);
    std::ifstream count(FolderViews::filePath());
    CHECK(std::count(std::istreambuf_iterator<char>(count), {}, '\n') == 2);

    // odd names: tabs, new lines, backslashes and spaces at the ends
    for (const std::string name : {"/x/a\tb", "/x/line\nbreak", "/x/back\\slash\\n", "/x/ spaced "}) {
        CHECK(FolderViews::remember(name, pictures));
        CHECK(FolderViews::find(name) == pictures);
    }
    CHECK(!FolderViews::find("/x/back\\slash\n"));
    CHECK(!FolderViews::remember("", pictures));

    // a damaged line is skipped, out of range values are brought back in range, and nothing else is lost
    std::ofstream(FolderViews::filePath(), std::ios::app) << "garbage\n1 9999 2 1\t/big\n7 -5 0 0\t/odd\n0 96 9 1\t/badkey\n";
    CHECK(FolderViews::find("/big") == (FolderViewChoice {ViewMode::Grid, 256, {SortKey::Type, true}}));
    CHECK(FolderViews::find("/odd") == (FolderViewChoice {ViewMode::Details, 48, {SortKey::Name, false}}));
    CHECK(!FolderViews::find("/badkey"));
    CHECK(FolderViews::find("/home/me/Downloads") == downloads);
    CHECK(FolderViews::remember("/home/me/Music", fallback));          // rewriting drops the damaged lines
    CHECK(FolderViews::find("/big") && FolderViews::find("/home/me/Pictures") == smaller);

    // no temporary file is left behind
    int files = 0;
    for ([[maybe_unused]] const auto& item : fs::directory_iterator(work / "ChaoticFiles")) ++files;
    CHECK(files == 1);

    // the rules of the view
    CHECK(FolderViews::modeFromNumber(1) == ViewMode::Grid);
    CHECK(FolderViews::modeFromNumber(0) == ViewMode::Details && FolderViews::modeFromNumber(5) == ViewMode::Details);
    CHECK(FolderViews::otherMode(ViewMode::Grid) == ViewMode::Details && FolderViews::otherMode(ViewMode::Details) == ViewMode::Grid);
    CHECK(FolderViews::zoomedGridSize(96, 1) == 112 && FolderViews::zoomedGridSize(96, -1) == 80);
    CHECK(FolderViews::zoomedGridSize(250, 1) == 256 && FolderViews::zoomedGridSize(50, -1) == 48);

    // when the settings folder cannot be written, the save fails and nothing is stored
    setenv("XDG_CONFIG_HOME", "/proc/nonexistent", 1);
    CHECK(!FolderViews::remember("/a", pictures));
    CHECK(!FolderViews::find("/a"));

    if (hadConfig) setenv("XDG_CONFIG_HOME", oldConfig.c_str(), 1);
    else unsetenv("XDG_CONFIG_HOME");
}

static void testFolderIconList(const fs::path& root)
{
    using namespace FolderIconList;
    const char* before = std::getenv("XDG_CONFIG_HOME");
    const std::string old = before ? before : "";
    setenv("XDG_CONFIG_HOME", (root / "iconlist").c_str(), 1);
    CHECK(find("/a").empty() && set("/a", "music;green") && set("/a/b\\c\nd", ";red") && set("/ab", "star;"));
    CHECK(find("/a") == "music;green" && find("/a/b\\c\nd") == ";red");
    std::ifstream file(filePath());
    CHECK(std::count(std::istreambuf_iterator<char>(file), {}, '\n') == 3);
    moved("/a", "/x/a");
    CHECK(find("/a").empty() && find("/x/a") == "music;green" && find("/x/a/b\\c\nd") == ";red" && find("/ab") == "star;");
    copied("/x/a", "/y");
    CHECK(find("/x/a") == "music;green" && find("/y") == "music;green" && find("/y/b\\c\nd") == ";red");
    forget("/y");
    CHECK(find("/y").empty() && find("/y/b\\c\nd").empty() && set("/ab", "") && find("/ab").empty());
    forget("/x");
    CHECK(fs::file_size(filePath()) == 0);
    if (before) setenv("XDG_CONFIG_HOME", old.c_str(), 1);
    else unsetenv("XDG_CONFIG_HOME");
}

static void testFolderIcons(const fs::path& root)
{
    CHECK(FolderIcons::make("music", "green") == "music;green");
    CHECK(FolderIcons::make("", "") == "");
    CHECK(FolderIcons::iconOf("music;green") == "music" && FolderIcons::colorOf("music;green") == "green");
    CHECK(FolderIcons::iconOf(";green") == "" && FolderIcons::colorOf(";green") == "green");
    CHECK(FolderIcons::iconOf("music") == "music" && FolderIcons::colorOf("music") == "");

    const fs::path work = root / "foldericons";
    fs::create_directories(work / "plain");
    fs::create_directories(work / "styled" / "inside");
    touch(work / "file.txt");
    fs::create_directory_symlink(work / "styled", work / "link");

    CHECK(FolderIcons::read((work / "plain").string()).empty());
    const Outcome saved = FolderIcons::write((work / "styled").string(), "music;green");
    if (!saved.ok) {                       // the temporary folder is on a filesystem without attributes
        std::printf("skipped folder icon tests: %s\n", saved.error.c_str());
        return;
    }
    CHECK(FolderIcons::read((work / "styled").string()) == "music;green");
    CHECK(FolderIcons::read((work / "link").string()) == "music;green");

    CHECK(FolderIcons::write((work / "file.txt").string(), "star;red").ok);    // a file is skipped, not changed
    CHECK(FolderIcons::read((work / "file.txt").string()).empty());
    CHECK(!FolderIcons::write((work / "missing").string(), "star;red").ok);

    // it shows in a listing, and a change counts as a change
    const auto find = [&work](const std::string& name) {
        for (Entry& entry : listDirectory(work.string(), {}).entries)
            if (entry.name == name) return entry;
        return Entry();
    };
    Entry before = find("styled");
    CHECK(before.customIcon == "music;green");
    CHECK(find("link").customIcon == "music;green");
    CHECK(find("plain").customIcon.empty());

    // it follows a rename, and a copy of the folder keeps it
    fs::rename(work / "styled", work / "renamed");
    CHECK(FolderIcons::read((work / "renamed").string()) == "music;green");
    fs::create_directories(work / "copies");
    Transfer copy(TransferKind::Copy, {(work / "renamed").string()}, (work / "copies").string(), {});
    copy.run();
    CHECK(FolderIcons::read((work / "copies" / "renamed").string()) == "music;green");

    CHECK(FolderIcons::write((work / "renamed").string(), "").ok);
    CHECK(FolderIcons::read((work / "renamed").string()).empty());
    Entry after = find("renamed");
    after.name = before.name;
    after.path = before.path;
    CHECK(!sameOnDisk(before, after));
    CHECK(FolderIcons::write((work / "plain").string(), "").ok);               // nothing to remove is fine
}

static void testSearch(const fs::path& root)
{
    CHECK(FileSearch::nameMatches("Holiday Photo.PNG", "photo"));
    CHECK(!FileSearch::nameMatches("notes.txt", "photo"));

    const fs::path work = root / "search";
    fs::create_directories(work / "a" / "b");
    fs::create_directories(work / ".secret");
    touch(work / "report.txt");
    touch(work / "a" / "REPORT-2.pdf");
    touch(work / "a" / "b" / "old report");
    touch(work / ".secret" / "report-hidden");
    touch(work / "a" / "other.txt");
    fs::create_directory_symlink(work / "a", work / "loop");

    std::vector<Entry> found;
    const auto collect = [&found](std::vector<Entry> batch) {
        found.insert(found.end(), batch.begin(), batch.end());
    };
    FileSearch::run(work.string(), "report", false, 100, collect, {});
    CHECK(found.size() == 3);                       // no hidden, and the link is not walked
    for (const Entry& entry : found) CHECK(entry.location == PathBar::parent(entry.path));

    found.clear();
    FileSearch::run(work.string(), "report", true, 100, collect, {});
    CHECK(found.size() == 4);

    found.clear();
    FileSearch::run(work.string(), "report", false, 2, collect, {});
    CHECK(found.size() == 2);

    found.clear();
    FileSearch::run(work.string(), "report", false, 100, collect, [] { return true; });
    CHECK(found.empty());

    FolderView view;
    view.setEntries({fileEntry("apple"), fileEntry("banana"), fileEntry("cherry")}, view.sort());
    view.setFilter("AN");
    CHECK(view.count() == 1 && view.at(0).name == "banana");
    view.setFilter("");
    CHECK(view.count() == 3);
    view.addEntries({fileEntry("avocado")});
    CHECK(view.count() == 4 && view.at(1).name == "avocado");
    view.selectRows({0, 2}, false);
    CHECK(view.selectedCount() == 2);
    view.selectRows({3}, true);
    CHECK(view.selectedCount() == 3);
    view.selectRows({99, -1}, false);
    CHECK(view.selectedCount() == 0);
}

static void testSearchInside(const fs::path& root)
{
    CHECK(FileSearch::findInside("one\n  Two Words  \nthree\n", "two") == "line 2: Two Words");
    CHECK(FileSearch::findInside("first\r\nthe word\r\n", "WORD") == "line 2: the word");
    CHECK(FileSearch::findInside("word", "word") == "line 1: word");
    CHECK(FileSearch::findInside("no match", "word").empty());
    CHECK(FileSearch::findInside("word", "").empty());
    CHECK(FileSearch::findInside(std::string("bin\0word", 8), "word").empty());     // binary

    const std::string far(5000, 'x');
    const std::string shown = FileSearch::findInside(far + "needle" + far, "needle");   // a long line shows the match
    CHECK(shown.find("needle") != std::string::npos && shown.size() < 200);
    std::string wide;
    for (int i = 0; i < 300; ++i) wide += "\xC3\xA9";
    const std::string cut = FileSearch::findInside(wide + "needle" + wide, "needle");   // never inside a letter
    const std::string body = cut.substr(cut.find(": ") + 2);
    CHECK((static_cast<unsigned char>(body.front()) & 0xC0) != 0x80);
    CHECK((static_cast<unsigned char>(body.back()) & 0xC0) == 0x80 || body.back() == 'e');

    const fs::path work = root / "inside";
    fs::create_directories(work / "src" / "deep");
    fs::create_directories(work / ".hidden");
    touch(work / "top.txt", "a needle here\n");
    touch(work / "src" / "deep" / "code.cpp", "int x;\n\nint needle;\nneedle again\n");
    touch(work / "src" / "needle.txt", "nothing inside\n");                            // only its name matches
    touch(work / ".hidden" / "secret.txt", "needle\n");
    std::ofstream(work / "binary.bin", std::ios::binary) << std::string("x\0needle", 8);
    std::ofstream(work / "big.txt").seekp(33 * 1024 * 1024) << "needle";
    fs::create_directory_symlink(work / "src", work / "loop");
    fs::create_symlink(work / "top.txt", work / "link.txt");
    mkfifo((work / "pipe").c_str(), 0600);                                              // must not hang on this

    const auto search = [&work](bool hidden) {
        std::vector<Entry> found;
        FileSearch::runInside(work.string(), "needle", hidden, 100, [&found](std::vector<Entry> batch) {
            found.insert(found.end(), batch.begin(), batch.end());
        }, {});
        return found;
    };
    const auto found = search(false);
    CHECK(found.size() == 2);
    for (const Entry& entry : found) {
        if (entry.name == "top.txt") CHECK(entry.location == "line 1: a needle here");
        else CHECK(entry.name == "code.cpp" && entry.location == "src/deep, line 3: int needle;");
    }
    CHECK(search(true).size() == 3);

    std::vector<Entry> none;
    FileSearch::runInside(work.string(), "needle", false, 100, [&none](std::vector<Entry> batch) { none.insert(none.end(), batch.begin(), batch.end()); },
                          [] { return true; });
    CHECK(none.empty());                                                                // cancelled
}

static void testDiskUsage(const fs::path& root)
{
    const fs::path work = root / "usage";
    fs::create_directories(work / "big" / "inside");
    fs::create_directories(work / "small");
    fs::create_directories(work / "empty");
    const auto write = [](const fs::path& path, std::size_t size) { std::ofstream(path, std::ios::binary) << std::string(size, 'x'); };
    write(work / "big" / "inside" / "a.bin", 3 * 1024 * 1024);
    write(work / "big" / "b.bin", 1024 * 1024);
    write(work / "small" / "c.bin", 64 * 1024);
    write(work / "file.bin", 256 * 1024);
    fs::create_directory_symlink(work / "big", work / "loop");
    sync();

    int reports = 0;
    const UsageReport report = scanUsage(work.string(), [&reports](const UsageReport&) { ++reports; }, {});
    CHECK(report.finished && report.done == report.count && report.count == 5);
    CHECK(reports > 0);
    CHECK(report.items.size() == 5 && report.items[0].name == "big" && report.items[0].folder);
    CHECK(report.items[0].files == 2 && report.items[0].bytes >= 4 * 1024 * 1024);
    CHECK(report.items[1].name == "file.bin" && !report.items[1].folder);
    CHECK(report.items[2].name == "small");
    for (std::size_t i = 1; i < report.items.size(); ++i) CHECK(report.items[i - 1].bytes >= report.items[i].bytes);
    std::uint64_t sum = 0;
    for (const UsageItem& item : report.items) sum += item.bytes;
    CHECK(sum == report.total);
    for (const UsageItem& item : report.items) CHECK(item.name != "loop" || item.bytes < 1024 * 1024);   // links are not followed

    const UsageReport stopped = scanUsage(work.string(), {}, [] { return true; });
    CHECK(!stopped.finished);
    const UsageReport missing = scanUsage((work / "nothing").string(), {}, {});
    CHECK(missing.finished && missing.unreadable == 1 && missing.items.empty());

    const fs::path many = root / "usage-many";
    fs::create_directories(many);
    for (std::size_t i = 0; i < kMaxUsageItems + 5; ++i) touch(many / ("f" + std::to_string(i)));
    const UsageReport crowded = scanUsage(many.string(), {}, {});
    CHECK(crowded.items.size() == kMaxUsageItems && crowded.hiddenItems == 5);

    const FolderScan proc = scanFolder("/proc/self/fd", {}, {}, true);                  // the disk rule itself
    CHECK(proc.finished);
}

static void testRecent(const fs::path& root)
{
    setenv("XDG_DATA_HOME", (root / "recent-data").c_str(), 1);
    fs::create_directories(root / "recent-data");
    const fs::path a = root / "recent-a", b = root / "recent b";
    touch(a);
    touch(b);
    RecentFiles::add(a.string());
    RecentFiles::add(b.string());
    RecentFiles::add(a.string());
    auto items = RecentFiles::list();
    CHECK(items.size() == 2 && items[0] == a.string());

    fs::remove(a);
    items = RecentFiles::list();
    CHECK(items.size() == 1 && items[0] == b.string());

    const auto parsed = RecentFiles::parseXbel("<bookmark href=\"file:///tmp/a%20b.txt\" added=\"x\"><bookmark href=\"https://x\"/>"
                                               "<bookmark href=\"file:///tmp/c%26d\"/>");
    CHECK(parsed.size() == 2 && parsed[0] == "/tmp/a b.txt" && parsed[1] == "/tmp/c&d");

    const ListResult listed = listDirectory(PathBar::kRecentLocation, {});
    CHECK(listed.ok && listed.entries.size() == 1 && listed.entries[0].location == root.string());
    RecentFiles::clear();
    CHECK(RecentFiles::list().empty());
}

static void testShortcuts()
{
    ShortcutMap map;
    CHECK(map.keysOf("copy").size() == 1 && map.keysOf("copy")[0] == "Ctrl+C");
    CHECK(map.keysOf("nextTab").size() == 2);
    CHECK(map.keysOf("nothing").empty());

    map.set("copy", "Ctrl+Y");
    CHECK(map.keysOf("copy")[0] == "Ctrl+Y" && map.isCustom("copy"));

    map.set("paste", "Ctrl+Y");                      // one key, one action
    CHECK(map.keysOf("copy").empty() && map.keysOf("paste")[0] == "Ctrl+Y");

    map.set("refresh", "");
    CHECK(map.keysOf("refresh").empty());

    map.resetAll();
    CHECK(map.keysOf("copy")[0] == "Ctrl+C" && !map.isCustom("copy"));

    // every default key is used once
    std::vector<std::string> seen;
    for (const ShortcutAction& action : map.actions())
        for (const std::string& key : action.defaults) {
            CHECK(std::find(seen.begin(), seen.end(), key) == seen.end());
            seen.push_back(key);
        }
}

static void testDrives()
{
    const auto drives = Drives::parseLsblk(
        "PATH=\"/dev/sda1\" LABEL=\"My Disk\" FSTYPE=\"ext4\" SIZE=\"1073741824\" MOUNTPOINT=\"\" TYPE=\"part\"\n"
        "PATH=\"/dev/sdb\" LABEL=\"\" FSTYPE=\"\" SIZE=\"2048\" MOUNTPOINT=\"/mnt/a b\" TYPE=\"disk\"\n");
    CHECK(drives.size() == 2);
    CHECK(drives[0].device == "/dev/sda1" && drives[0].label == "My Disk" && drives[0].size == 1073741824);
    CHECK(drives[0].displayName() == "My Disk" && drives[1].displayName() == "2.0 KiB Volume");
    CHECK(drives[1].mountPoint == "/mnt/a b");
    CHECK(Places::driveFromMountInfo("36 25 8:17 / /run/media/me/USB rw - ext4 /dev/sdb1 rw").device == "/dev/sdb1");
}

static void testPhones()
{
    const std::string list =
        "Drive(0): Samsung SSD 980 1TB\n"
        "  Type: GProxyDrive (GProxyVolumeMonitorUDisks2)\n"
        "  Volume(0): New Volume\n"
        "    activation_root=file:///run/media/me/New\n"
        "Volume(0): POCO X3 Pro\n"
        "  Type: GProxyVolume (GProxyVolumeMonitorMTP)\n"
        "  activation_root=mtp://Xiaomi_POCO_X3_Pro_6a91fef5/\n"
        "  can_mount=1\n"
        "  Mount(0): POCO X3 Pro -> mtp://Xiaomi_POCO_X3_Pro_6a91fef5/\n"
        "    Type: GProxyShadowMount (GProxyVolumeMonitorMTP)\n"
        "    default_location=mtp://Xiaomi_POCO_X3_Pro_6a91fef5/\n"
        "Volume(1): Camera\n"
        "  activation_root=gphoto2://Canon_EOS/\n"
        "Mount(1): mtp -> mtp://Xiaomi_POCO_X3_Pro_6a91fef5/\n"
        "  Type: GDaemonMount\n"
        "Mount(2): nas -> davs://me@nas:8443/my%20files\n"
        "  Type: GDaemonMount\n";
    // the folder need not exist or answer: only the list counts
    const auto phones = Phones::parseGioList(list, "/run/user/1000/gvfs");
    CHECK(phones.size() == 2);
    CHECK(phones[0].name == "POCO X3 Pro" && phones[0].uri == "mtp://Xiaomi_POCO_X3_Pro_6a91fef5/");
    CHECK(phones[0].path == "/run/user/1000/gvfs/mtp:host=Xiaomi_POCO_X3_Pro_6a91fef5");
    CHECK(phones[1].name == "Camera" && phones[1].uri == "gphoto2://Canon_EOS/" && phones[1].path.empty());      // not mounted
    CHECK(Phones::isPhoneUri("mtp://x/") && !Phones::isPhoneUri("smb://nas/files"));
    CHECK(Phones::parseGioList("", "/g").empty());

    CHECK(NetworkShares::mountedUris(list).size() == 2 && NetworkShares::mountedUris("").empty());
    const auto shares = NetworkShares::list(list);
    CHECK(shares.size() == 1 && shares[0].name == "nas" && shares[0].uri == "davs://me@nas:8443/my%20files/");
    CHECK(shares[0].path == NetworkShares::mountsFolder() + "/dav:host=nas,port=8443,ssl=true,user=me,prefix=%2Fmy files");

    const std::string mounts = NetworkShares::mountsFolder();
    CHECK(Phones::isConnected(shares[0].path, list) && Phones::isConnected(shares[0].path + "/a/b", list));
    CHECK(Phones::isConnected(mounts + "/mtp:host=Xiaomi_POCO_X3_Pro_6a91fef5/DCIM", list));
    CHECK(!Phones::isConnected(shares[0].path + "x", list) && !Phones::isConnected(mounts + "/gphoto2:host=Canon_EOS", list));
    CHECK(!Phones::isConnected(shares[0].path, "") && Phones::canOpen("/") && !Phones::canOpen("/no/such/folder"));
}

static void testNetwork()
{
    const NetworkShare smb = NetworkShares::parseMountName("smb-share:server=nas,share=files");
    CHECK(smb.name == "files on nas" && smb.uri == "smb://nas/files");
    CHECK(smb.path == NetworkShares::mountsFolder() + "/smb-share:server=nas,share=files");
    CHECK(NetworkShares::isOnServer(smb.path + "/a.pdf"));
    CHECK(!NetworkShares::isOnServer("/home/me/a.pdf"));
    CHECK(!NetworkShares::isOnServer(NetworkShares::mountsFolder() + "x/a.pdf"));

    const NetworkShare sftp = NetworkShares::parseMountName("sftp:host=server.local,port=2222,user=me");
    CHECK(sftp.name == "server.local" && sftp.uri == "sftp://me@server.local:2222/");

    const auto uriOf = [](const char* name) { return NetworkShares::parseMountName(name).uri; };
    CHECK(uriOf("dav:host=nas,port=8080,ssl=false,user=me") == "dav://me@nas:8080/");
    CHECK(uriOf("dav:host=nas,ssl=true,prefix=%2Fremote.php%2Fdav") == "davs://nas/remote.php/dav/");
    CHECK(uriOf("dav:host=nas,ssl=false,prefix=%2Fmy files") == "dav://nas/my%20files/");

    CHECK(NetworkShares::loginAnswers("dav://nas/", "me", "pw") == "me\npw\n");
    CHECK(NetworkShares::loginAnswers("davs://nas/a@b", "me", "pw") == "me\npw\n");
    CHECK(NetworkShares::loginAnswers("dav://me@nas/", "me", "pw") == "pw\n");
    CHECK(NetworkShares::loginAnswers("ftp://nas", "me", "pw") == "me\npw\n");
    CHECK(NetworkShares::loginAnswers("sftp://nas/", "me", "pw") == "pw\n");
    CHECK(NetworkShares::loginAnswers("smb://nas/files", "me", "pw") == "me\n\npw\n");

    // from an address to the folder's name and back
    for (const char* name : {"smb-share:server=nas,share=files", "smb-share:domain=home,server=nas,share=my files,user=me",
                             "sftp:host=server.local,port=2222,user=me", "ftp:host=nas", "dav:host=nas,port=8080,ssl=false,user=me",
                             "dav:host=nas,ssl=true,prefix=%2Fremote.php%2Fdav", "dav:host=nas,ssl=false,prefix=%2Fmy files"}) {
        const std::string uri = std::string(name).starts_with("smb-share:domain") ? "smb://home;me@nas/my%20files" : uriOf(name);
        CHECK(NetworkShares::folderNameOf(uri) == name);
    }
    CHECK(NetworkShares::folderNameOf("smb://nas/").empty() && NetworkShares::folderNameOf("mtp://phone/").empty());
    CHECK(NetworkShares::folderNameOf("sftp://[fe80::1]/") == "sftp:host=[fe80::1]" && NetworkShares::folderNameOf("nonsense").empty());

    CHECK(NetworkShares::parseMountName("something-else").uri.empty());
    CHECK(NetworkShares::parseMountName("mtp:host=phone").uri.empty());

    CHECK(NetworkShares::normalizeAddress(" nas/files ") == "smb://nas/files");
    CHECK(NetworkShares::normalizeAddress("sftp://me@host") == "sftp://me@host");
    CHECK(NetworkShares::normalizeAddress(" https://nas:8443/dav ") == "davs://nas:8443/dav");
    CHECK(NetworkShares::normalizeAddress("http://me@nas/dav") == "dav://me@nas/dav");
    CHECK(NetworkShares::normalizeAddress("davs://nas/dav") == "davs://nas/dav");
    CHECK(NetworkShares::normalizeAddress("\\\\nas\\files") == "smb://nas/files");
}

// a small WebDAV server in memory: only what the app asks for
struct FakeServer {
    std::map<std::string, std::string> files;                 // address without the host -> content
    std::set<std::string> folders {"/dav"};
    std::vector<std::string> asked;
    bool breakUploads = false;
    bool wholeOnly = false;                                   // can't send a part of a file

    HttpResponse answer(const HttpRequest& request)
    {
        const std::string base = "https://nas.test:8443";
        asked.push_back(request.method + " " + request.url.substr(base.size()));
        if (request.user != "me" || request.password != "secret") return {401, "", HttpFailure::None};
        std::string path = DavListing::unescaped(request.url.substr(base.size()));
        while (path.size() > 1 && path.back() == '/') path.pop_back();
        std::string to, overwrite, depth;
        bool onlyNew = false;
        for (const auto& [name, value] : request.headers) {
            if (name == "Destination") to = DavListing::unescaped(value.substr(base.size()));
            if (name == "Overwrite") overwrite = value;
            if (name == "Depth") depth = value;
            if (name == "If-None-Match") onlyNew = true;
        }
        const bool isFile = files.count(path) > 0, isFolder = folders.count(path) > 0;
        const auto below = [](const std::string& item, const std::string& folder) { return item == folder || item.rfind(folder + "/", 0) == 0; };
        if (request.method == "PROPFIND") {
            if (!isFile && !isFolder) return {404, "", HttpFailure::None};
            std::string xml = "<?xml version='1.0'?><D:multistatus xmlns:D='DAV:'>";
            const auto add = [&](const std::string& item, bool folder, std::size_t size) {
                xml += "<D:response><D:href>" + DavListing::escaped(item) + (folder ? "/" : "") + "</D:href><D:propstat><D:prop><D:resourcetype>"
                     + (folder ? "<D:collection/>" : "") + "</D:resourcetype>" + (folder ? "" : "<D:getcontentlength>" + std::to_string(size) + "</D:getcontentlength>")
                     + "<D:getlastmodified>Sun, 06 Nov 1994 08:49:37 GMT</D:getlastmodified></D:prop></D:propstat></D:response>";
            };
            add(path, isFolder, isFile ? files[path].size() : 0);
            if (depth == "1") {
                for (const std::string& folder : folders) if (folder != path && PathBar::parent(folder) == path) add(folder, true, 0);
                for (const auto& [file, content] : files) if (PathBar::parent(file) == path) add(file, false, content.size());
            }
            return {207, xml + "</D:multistatus>", HttpFailure::None};
        }
        if (request.method == "MKCOL") {
            if (isFile || isFolder) return {405, "", HttpFailure::None};
            folders.insert(path);
            return {201, "", HttpFailure::None};
        }
        if (request.method == "PUT") {
            if (onlyNew && isFile) return {412, "", HttpFailure::None};
            std::string content = request.body;
            if (!request.uploadFile.empty()) {
                std::ifstream in(request.uploadFile, std::ios::binary);
                content.assign(std::istreambuf_iterator<char>(in), {});
            }
            if (breakUploads) {
                files[path] = content.substr(0, content.size() / 2);
                return {0, "", HttpFailure::Other};
            }
            files[path] = content;
            return {201, "", HttpFailure::None};
        }
        if (!isFile && !isFolder) return {404, "", HttpFailure::None};
        if (request.method == "GET") {
            std::string range;
            for (const auto& [name, value] : request.headers) if (name == "Range") range = value;
            if (!range.empty() && !wholeOnly) {
                const std::size_t from = std::stoul(range.substr(6)), to = std::stoul(range.substr(range.find('-') + 1));
                return {206, files[path].substr(from, to - from + 1), HttpFailure::None};
            }
            if (request.downloadFile.empty()) return {200, files[path], HttpFailure::None};
            std::ofstream(request.downloadFile, std::ios::binary) << files[path];
            return {200, "", HttpFailure::None};
        }
        if (request.method == "DELETE") {
            std::erase_if(files, [&](const auto& file) { return below(file.first, path); });
            std::erase_if(folders, [&](const std::string& folder) { return below(folder, path); });
            return {204, "", HttpFailure::None};
        }
        if (overwrite == "F" && (files.count(to) || folders.count(to))) return {412, "", HttpFailure::None};
        std::map<std::string, std::string> moved;
        std::set<std::string> movedFolders;
        for (const auto& [file, content] : files) if (below(file, path)) moved[to + file.substr(path.size())] = content;
        for (const std::string& folder : folders) if (below(folder, path)) movedFolders.insert(to + folder.substr(path.size()));
        if (request.method == "MOVE") {
            std::erase_if(files, [&](const auto& file) { return below(file.first, path); });
            std::erase_if(folders, [&](const std::string& folder) { return below(folder, path); });
        }
        for (const auto& [file, content] : moved) files[file] = content;
        folders.insert(movedFolders.begin(), movedFolders.end());
        return {201, "", HttpFailure::None};
    }
};

static void testWebDav(const fs::path& root)
{
    const std::string here = (root / "dav").string(), there = "/webdav/nas.test:8443/dav";
    fs::create_directories(here + "/pics/deep");
    const auto write = [](const std::string& path, const std::string& text) { std::ofstream(path, std::ios::binary) << text; };
    const auto read = [](const std::string& path) { std::ifstream in(path, std::ios::binary); return std::string(std::istreambuf_iterator<char>(in), {}); };
    write(here + "/pics/a b#1.txt", "one");
    write(here + "/pics/deep/c.txt", "three");
    const std::string oldCache = std::getenv("XDG_CACHE_HOME") ? std::getenv("XDG_CACHE_HOME") : "";
    setenv("XDG_CACHE_HOME", (root / "davcache").string().c_str(), 1);

    FakeServer server;
    WebDav::setTransport([&server](const HttpRequest& request) { return server.answer(request); });
    CHECK(!WebDav::isRemote(there));
    CHECK(!WebDav::connect("smb://nas/x", "me", "secret", {}).ok);
    CHECK(WebDav::connect("davs://nas.test:8443/dav", "me", "wrong", {}).error == "The user name or the password is wrong.");
    CHECK(WebDav::connect("davs://nas.test:8443/nothing", "me", "secret", {}).error == "This folder is not on the server.");
    CHECK(WebDav::connect("davs://nas.test:8443/dav/", "me", "secret", {}).ok);
    CHECK(WebDav::isRoot(there) && WebDav::isRemote(there + "/x") && !WebDav::isRemote(there + "x"));
    CHECK(PathBar::isTop(there) && PathBar::tabTitle(there) == "nas.test");

    // names that could lead out of the folder are left out, and the folder itself is not in it
    const auto listed = DavListing::entries("<d:multistatus><d:response><d:href>http://h/p/dav/</d:href></d:response>"
        "<d:response><d:href>/p/dav/..</d:href></d:response><d:response><d:href>/p/dav/%2e%2e%2fevil</d:href></d:response>"
        "<d:response><d:href>/p/dav/R&amp;D%20caf%C3%A9.pdf</d:href><d:getcontentlength>7</d:getcontentlength></d:response></d:multistatus>", there);
    CHECK(listed.size() == 1 && listed[0].name == "R&D café.pdf" && listed[0].size == 7 && listed[0].path == there + "/R&D café.pdf");

    // up, with a folder in a folder
    TransferResult result = Transfer(TransferKind::Copy, {here + "/pics"}, there, {}).run();
    CHECK(result.errors.empty() && result.done.size() == 1);
    CHECK(server.files["/dav/pics/a b#1.txt"] == "one" && server.files["/dav/pics/deep/c.txt"] == "three");
    CHECK(std::none_of(server.asked.begin(), server.asked.end(), [](const std::string& line) { return line.rfind("MOVE", 0) == 0; }));
    CHECK(listDirectory(there + "/pics", {}).entries.size() == 2);

    // down again
    fs::create_directories(here + "/back");
    result = Transfer(TransferKind::Copy, {there + "/pics"}, here + "/back", {}).run();
    CHECK(result.errors.empty() && read(here + "/back/pics/a b#1.txt") == "one" && read(here + "/back/pics/deep/c.txt") == "three");
    CHECK(fs::directory_iterator(here + "/back/pics") != fs::directory_iterator() && !fs::exists(here + "/back/pics/.a b#1.txt.part-" + std::to_string(getpid())));

    // a name that is taken: keep both, then replace, and a replacement that breaks off leaves the old file
    write(here + "/n.txt", "new");
    server.files["/dav/n.txt"] = "old";
    Transfer::Events keep, replace;
    keep.conflict = [](const auto&, const auto&) { return ConflictAnswer {ConflictChoice::KeepBoth, false}; };
    replace.conflict = [](const auto&, const auto&) { return ConflictAnswer {ConflictChoice::Overwrite, false}; };
    CHECK(Transfer(TransferKind::Copy, {here + "/n.txt"}, there, keep).run().errors.empty());
    CHECK(server.files["/dav/n.txt"] == "old" && server.files["/dav/n (2).txt"] == "new");
    server.breakUploads = true;
    CHECK(Transfer(TransferKind::Move, {here + "/n.txt"}, there, replace).run().errors.size() == 1);
    CHECK(server.files["/dav/n.txt"] == "old" && fs::exists(here + "/n.txt"));
    CHECK(!Transfer(TransferKind::Move, {here + "/pics"}, there + "/pics/deep", {}).run().errors.empty() && fs::exists(here + "/pics/deep/c.txt"));
    server.breakUploads = false;
    const auto parts = std::count_if(server.files.begin(), server.files.end(), [](const auto& file) { return file.first.find(".part-") != std::string::npos; });
    CHECK(parts == 0);
    CHECK(Transfer(TransferKind::Move, {here + "/n.txt"}, there, replace).run().errors.empty());
    CHECK(server.files["/dav/n.txt"] == "new" && !fs::exists(here + "/n.txt"));

    // on the server itself nothing passes through this device
    server.asked.clear();
    CHECK(Transfer(TransferKind::Move, {there + "/n.txt"}, there + "/pics", {}).run().errors.empty());
    CHECK(server.files.count("/dav/pics/n.txt") == 1 && server.files.count("/dav/n.txt") == 0);
    CHECK(std::none_of(server.asked.begin(), server.asked.end(), [](const std::string& line) { return line.rfind("GET", 0) == 0 || line.rfind("PUT", 0) == 0; }));

    // moving down deletes from the server only what arrived
    result = Transfer(TransferKind::Move, {there + "/pics"}, here, replace).run();
    CHECK(result.errors.empty() && server.folders.count("/dav/pics") == 0 && read(here + "/pics/n.txt") == "new");

    CHECK(FileOps::createFolder(there + "/f").ok && !FileOps::createFolder(there + "/f").ok);
    CHECK(FileOps::createFile(there + "/f/e.txt").ok && !FileOps::createFile(there + "/f/e.txt").ok);
    CHECK(FileOps::uniquePath(there + "/f/e.txt") == there + "/f/e (2).txt");
    CHECK(FileOps::rename(there + "/f/e.txt", there + "/f/g.txt").ok && server.files.count("/dav/f/g.txt") == 1);
    CHECK(!Trash::moveToTrash(there + "/f", nullptr).ok && server.folders.count("/dav/f") == 1);
    std::size_t matches = 0;
    FileSearch::run(there, "G.TX", false, 10, [&](std::vector<Entry> batch) { matches += batch.size(); }, {});
    CHECK(matches == 1);

    std::string copy;
    WebDav::list(there + "/f");
    CHECK(WebDav::isAtHand(here + "/pics/n.txt", copy) && copy == here + "/pics/n.txt" && !WebDav::isAtHand(there + "/f/g.txt", copy));
    CHECK(WebDav::localCopy(there + "/f/g.txt", copy, {}, {}).ok && WebDav::isAtHand(there + "/f/g.txt", copy) && fs::exists(copy) && fs::path(copy).filename() == "g.txt");
    // small previews: files on the server too, except songs, and a file is only downloaded once
    CHECK(Thumbnails::changedAt(there + "/f/g.txt", "image") && Thumbnails::changedAt(there + "/f/g.txt", "pdf") && Thumbnails::changedAt(there + "/f/g.txt", "video")
          && !Thumbnails::changedAt(there + "/f/g.txt", "audio"));
    CHECK(!Thumbnails::changedAt(there + "/f/none.png", "image") && Thumbnails::changedAt(here + "/pics/n.txt", "pdf"));
    CHECK(Thumbnails::source(here + "/pics/n.txt", "image", {}) == here + "/pics/n.txt" && Thumbnails::source(there + "/f/g.txt", "pdf", {}) == copy);
    CHECK(Thumbnails::source(there + "/f/none.mp4", "video", {}) == there + "/f/none.mp4");
    WebDav::clearCopies();
    CHECK(!fs::exists(copy) && Thumbnails::source(there + "/f/g.txt", "image", {}) == copy && fs::exists(copy));
    CHECK(std::distance(fs::directory_iterator(fs::path(copy).parent_path()), fs::directory_iterator()) == 1);
    CHECK(Thumbnails::source(there + "/f/none.png", "image", {}).empty());
    WebDav::clearCopies();
    CHECK(!fs::exists(copy));

    // a file read here and there, over the edges of what is asked for at once
    std::string film(700 * 1024, '\0');
    for (std::size_t i = 0; i < film.size(); ++i) film[i] = static_cast<char>(i * 31 + i / 997);
    server.files["/dav/f/film.mp4"] = film;
    WebDav::list(there + "/f");
    CHECK(!RemoteFile::open(here + "/pics/n.txt", {}));
    const auto remote = RemoteFile::open(there + "/f/film.mp4", {});
    std::string part(300 * 1024, '\0');
    CHECK(remote && remote->size() == film.size());
    CHECK(remote->read(200 * 1024, part.data(), part.size()) == 300 * 1024 && part == film.substr(200 * 1024, part.size()));
    const std::size_t questions = server.asked.size();
    CHECK(remote->read(1000, part.data(), 500) == 500 && part.substr(0, 500) == film.substr(1000, 500) && server.asked.size() == questions);
    CHECK(remote->read(film.size() - 10, part.data(), 500) == 10 && part.substr(0, 10) == film.substr(film.size() - 10));
    CHECK(remote->read(film.size(), part.data(), 500) == -1);
    server.wholeOnly = true;
    CHECK(RemoteFile::open(there + "/f/film.mp4", {})->read(0, part.data(), 500) == -1);
    server.wholeOnly = false;

    // what takes up the space there; looking into other folders doesn't make the app forget the one that is shown
    server.folders.insert("/dav/f/deep");
    server.files["/dav/f/deep/a.bin"] = std::string(5000, 'a');
    WebDav::list(there);
    Entry shown;
    const UsageReport usage = scanUsage(there, {}, {});
    CHECK(usage.finished && usage.unreadable == 0 && usage.items.front().name == "f" && usage.items.front().bytes >= film.size() + 5000);
    CHECK(WebDav::known(there + "/f", shown) && !WebDav::known(there + "/f/deep/a.bin", shown));
    server.files.erase("/dav/f/film.mp4");
    server.files.erase("/dav/f/deep/a.bin");
    server.folders.erase("/dav/f/deep");

    // uploads: what may go, and files another app only gives the content of
    CHECK(WebDav::onlyServer() == there && WebDav::canUpload({here + "/pics"}));
    CHECK(!WebDav::canUpload({}) && !WebDav::canUpload({here + "/pics", there + "/f"}));
    CHECK(SharedFiles::safeName("../../a\nb", {}) == ".._.._a_b" && SharedFiles::safeName("..", {}) == "Shared file");
    CHECK(SharedFiles::safeName("", {"Shared file"}) == "Shared file (2)" && SharedFiles::safeName("a.jpg", {"a.jpg", "a (2).jpg"}) == "a (3).jpg");
    CHECK(SharedFiles::safeName(std::string(239, 'x') + "\u00e4", {}) == std::string(239, 'x'));
    const auto writes = [&write](const std::string& text, bool works) {
        return [text, works, &write](const std::string& target, const std::function<bool(std::uint64_t)>& wrote) {
            write(target, text);
            return wrote(text.size()) && works;
        };
    };
    std::string shared;
    {
        SharedFiles files({{"p.txt", "", writes("one", true)}, {"p.txt", "", writes("two", true)}, {"", here + "/pics/n.txt", {}}});
        CHECK(files.fetch([](const std::string&, std::uint64_t) {}, [] { return false; }).ok);
        CHECK(Transfer(TransferKind::Copy, files.paths(), there + "/f", {}).run().errors.empty());
        shared = files.paths().front();
        CHECK(fs::exists(shared));
    }
    CHECK(!fs::exists(shared) && fs::exists(here + "/pics/n.txt"));
    CHECK(server.files.count("/dav/f/p.txt") == 1 && server.files.count("/dav/f/p (2).txt") == 1 && server.files.count("/dav/f/n.txt") == 1);
    UploadChoice choice;
    CHECK(!choice.open() && !choice.takeServer() && !choice.ready(false, false, 1));
    CHECK(!choice.chooseFiles(there + "/f").empty() && choice.browsing() && !choice.choosesPlace());
    CHECK(choice.tap(true) == UploadChoice::Tap::OpenFolder && choice.tap(false) == UploadChoice::Tap::Tick);
    CHECK(!choice.ready(false, false, 0) && choice.ready(true, false, 1) && choice.summary("1 selected") == "1 selected");
    CHECK(choice.sources({"/x"}) == std::vector<std::string> {"/x"} && choice.destination("/shown") == there + "/f");
    CHECK(choice.backLeaves(false) && !choice.backLeaves(true) && !choice.takeServer());
    CHECK(choice.choosePlace({"/a"}, 2) == there && choice.browsing() && choice.choosesPlace() && choice.summary("") == Format::itemCount(3));
    CHECK(choice.tap(false) == UploadChoice::Tap::Nothing && !choice.ready(true, false, 0) && !choice.ready(false, true, 0) && choice.ready(false, false, 0));
    CHECK(choice.sources({"/x"}) == std::vector<std::string> {"/a"} && choice.destination(there) == there);
    choice.close();
    CHECK(!choice.open() && choice.summary("x").empty());

    // an item sent before it must not leave the question without the details of the file that is there
    std::string described;
    CHECK(FileOps::createFolder(here + "/newer").ok);
    Transfer(TransferKind::Copy, {here + "/newer", here + "/pics/n.txt"}, there + "/f",
             {{}, [&described](const std::string&, const std::string& target) { described = FileOps::describe(target); return ConflictAnswer {ConflictChoice::Skip, false}; }}).run();
    CHECK(!described.empty());
    SharedFiles broken({{"q", "", writes("x", false)}});
    CHECK(!broken.fetch([](const std::string&, std::uint64_t) {}, [] { return false; }).error.empty());
    SharedFiles stopped({{"q", "", writes("x", true)}});
    const Outcome stop = stopped.fetch([](const std::string&, std::uint64_t) {}, [] { return true; });
    CHECK(!stop.ok && stop.error.empty());

    // a cancelled upload whose part the server only puts there after it was told to delete it
    std::mutex busy;
    std::string late;
    WebDav::setTransport([&](const HttpRequest& request) {
        std::lock_guard guard(busy);
        if (request.method == "PUT" && !late.empty()) return HttpResponse {0, "", HttpFailure::Cancelled};
        const HttpResponse response = server.answer(request);
        if (request.method == "DELETE" && !late.empty()) server.files["/dav/f/late.txt"] = std::exchange(late, {});
        return response;
    });
    const auto left = [&] { std::lock_guard guard(busy); return server.files.count("/dav/f/late.txt") ? server.files["/dav/f/late.txt"] : "none"; };
    const auto pause = [] { std::this_thread::sleep_for(std::chrono::milliseconds(400)); };
    write(here + "/late.txt", "complete");
    WebDav::setLeftoverChecks({50, 150});
    late = "comp";
    CHECK(!WebDav::upload(here + "/late.txt", there + "/f/late.txt", false, {}, {}).ok && left() == "comp");
    pause();
    CHECK(left() == "none");
    late = "somebody else's longer file";
    CHECK(!WebDav::upload(here + "/late.txt", there + "/f/late.txt", false, {}, {}).ok);
    pause();
    CHECK(left() == "somebody else's longer file");
    CHECK(FileOps::removeTree(there + "/f/late.txt", {}).ok);
    late = "comp";
    CHECK(!WebDav::upload(here + "/late.txt", there + "/f/late.txt", false, {}, {}).ok);
    write(here + "/late.txt", "new");                          // sent again before the first check, and smaller than before
    CHECK(WebDav::upload(here + "/late.txt", there + "/f/late.txt", true, {}, {}).ok);
    pause();
    CHECK(left() == "new");
    WebDav::setLeftoverChecks({2000, 10000});

    CHECK(!FileOps::removeTree(there, {}).ok && FileOps::removeTree(there + "/f", {}).ok && server.folders.count("/dav/f") == 0);
    CHECK(WebDav::disconnect("davs://nas.test:8443/dav/").ok && !WebDav::isRemote(there));
    CHECK(choice.choosePlace({"/a"}, 0).empty() && !choice.browsing() && choice.backLeaves(true) && choice.takeServer() && choice.browsing());
    WebDav::setTransport({});
    if (oldCache.empty()) unsetenv("XDG_CACHE_HOME");
    else setenv("XDG_CACHE_HOME", oldCache.c_str(), 1);
}

static void testSavedServers(const fs::path& root)
{
    using namespace SavedServers;
    const auto share = [](const char* name) { return NetworkShares::parseMountName(name); };
    const NetworkShare dav = share("dav:host=nas.local,ssl=true,user=me,prefix=%2Fdav");
    CHECK(isOn("davs://nas.local/dav", dav) && isOn("davs://me@NAS.local/dav/", dav) && isOn("davs://nas.local/dav/a", dav));
    CHECK(!isOn("davs://you@nas.local/dav", dav) && !isOn("davs://nas.local/dav2", dav) && !isOn("davs://nas.local/", dav));
    CHECK(!isOn("dav://nas.local/dav", dav) && !isOn("davs://nas.local:8443/dav", dav));
    CHECK(isOn("smb://nas/files", share("smb-share:server=nas,share=files")));
    CHECK(isOn("sftp://me@host/home/me", share("sftp:host=host,user=me")));
    CHECK(isOn("dav://nas/my files", share("dav:host=nas,ssl=false,prefix=%2Fmy files")));
    CHECK(nameOf("smb://nas/files/a") == "files on nas" && nameOf("davs://me@nas.local:8443/dav") == "nas.local");

    const auto all = entries({dav, share("smb-share:server=nas,share=files")}, {{"davs://nas.local/dav", "me"}, {"sftp://away/", ""}});
    CHECK(all.size() == 3 && all[0].address == "davs://nas.local/dav" && all[0].path == dav.path && all[1].address.empty());
    CHECK(all[2].name == "away" && all[2].path.empty() && all[2].address == "sftp://away/");

    // no password here: that would go to the real keyring
    const char* before = std::getenv("XDG_CONFIG_HOME");
    const std::string config = before ? before : "";
    const char* path = std::getenv("PATH");
    const std::string programs = path ? path : "";
    setenv("XDG_CONFIG_HOME", (root / "servers").c_str(), 1);
    setenv("PATH", "/nowhere", 1);
    CHECK(list().empty());
    CHECK(remember({"davs://nas/dav", "me"}, "").ok && remember({"sftp://b", ""}, "").ok && remember({"davs://nas/dav", "you"}, "").ok);
    CHECK((list() == std::vector<SavedServer> {{"davs://nas/dav", "you"}, {"sftp://b", ""}}));
    CHECK(!remember({"sftp://c", ""}, "secret").ok && !remember({"sftp://c", "a\tb"}, "").ok && list().size() == 2);
    CHECK(forget("davs://nas/dav").ok && list().size() == 1);
    setenv("PATH", programs.c_str(), 1);
    if (before) setenv("XDG_CONFIG_HOME", config.c_str(), 1);
    else unsetenv("XDG_CONFIG_HOME");
}

static void testPdfAndMediaPreview()
{
    const auto pages = PdfPages::parse("Pages:           2\nPage    1 size:  612 x 792 pts (letter)\nPage    1 rot:   0\n"
                                       "Page    2 size:  595.28 x 841.89 pts (A4)\nPage    2 rot:   90\nFile size: 9 bytes\n");
    CHECK(pages.size() == 2 && pages[0].width == 612 && pages[0].height == 792);
    CHECK(pages[1].width == 841.89 && pages[1].height == 595.28);
    CHECK(PdfPages::parse("").empty());

    CHECK(MediaControls::steppedVolume(1, 1) == 1 && MediaControls::steppedVolume(1, -1) == 0.95);
    CHECK(MediaControls::steppedVolume(0.03, -1) == 0 && MediaControls::steppedVolume(0, -3) == 0);
    CHECK(MediaControls::clockText(187999) == "3:07" && MediaControls::clockText(3787000) == "1:03:07" && MediaControls::clockText(-1) == "0:00");
}

static void testZoom()
{
    const auto near = [](double a, double b) { return std::abs(a - b) < 1e-6; };
    Zoom zoom;
    zoom.step(-1);
    CHECK(zoom.level() == 1 && !zoom.zoomed());
    zoom.step(1);
    CHECK(near(zoom.level(), 1.25) && zoom.zoomed());
    zoom.step(-1);
    CHECK(zoom.level() == 1);
    zoom.step(50);
    CHECK(zoom.level() == 8);
    zoom.by(0);
    CHECK(zoom.level() == 8);
    zoom.toggle();
    CHECK(zoom.level() == 1);
    zoom.toggle();
    CHECK(zoom.level() == 2.5);

    // what is under the pointer stays there, and nothing beyond the edges is shown
    CHECK(near(Zoom::offset({0, 100, 100}, 50, 1, 2), 25) && near(Zoom::offset({0, 100, 100}, 0, 1, 2), 0) && near(Zoom::offset({0, 100, 100}, 100, 1, 2), 50));
    CHECK(near(Zoom::offset({50, 100, 100}, 50, 2, 1), 0) && near(Zoom::offset({80, 100, 100}, 50, 2, 2), 50));
    // narrower than the view: in the middle until it is wider
    CHECK(near(Zoom::extent(40, 100, 2), 50) && near(Zoom::extent(40, 100, 4), 40));
    CHECK(near(Zoom::offset({0, 100, 40}, 50, 1, 2), 0) && near(Zoom::offset({0, 100, 40}, 50, 1, 4), 7.5) && near(Zoom::offset({0, 100, 40}, 0, 1, 4), 0));
    CHECK(near(Zoom::offset({300, 100, 0, true}, 50, 1, 2), 325) && near(Zoom::offset({325, 100, 0, true}, 50, 2, 1), 300));

    CHECK((Zoom::part(0, 100, 25, 50, 2) == PixelSpan {50, 100}) && (Zoom::part(10, 100, 0, 50, 2) == PixelSpan {0, 80}));
    CHECK((Zoom::part(0, 100, 90, 50, 2) == PixelSpan {180, 20}) && (Zoom::part(0, 100, 100, 50, 2) == PixelSpan {}));

    CHECK((Zoom::sharpSize({4000, 3000}, {1000, 750}, false) == PixelSize {4000, 3000}) && (Zoom::sharpSize({100, 80}, {100, 80}, false) == PixelSize {}));
    const PixelSize large = Zoom::sharpSize({12000, 9000}, {1000, 750}, false);
    CHECK(large.width > 5600 && large.width < 5700 && large.width * large.height <= 24000000);
    CHECK((Zoom::sharpSize({24, 24}, {200, 200}, true) == PixelSize {1600, 1600}));
}

static void testTextPreview(const fs::path& root)
{
    const fs::path file = root / "preview.txt";
    const auto rowsOf = [&file](const std::string& text) {
        touch(file, text);
        TextPreview preview;
        std::vector<std::string> rows;
        const Outcome outcome = preview.scan(file.string(), {}, {});
        if (!outcome.ok) return std::vector<std::string> {"! " + outcome.error};
        for (std::uint64_t i = 0; i < preview.rowCount(); ++i) rows.push_back(preview.row(i));
        CHECK(preview.row(preview.rowCount()).empty());
        return rows;
    };
    using Rows = std::vector<std::string>;
    CHECK(rowsOf("one\n\nthree") == (Rows {"one", "", "three"}));
    CHECK(rowsOf("one\r\ntwo\r\n") == (Rows {"one", "two"}));
    CHECK(rowsOf("\xEF\xBB\xBF" "first\n") == (Rows {"first"}));
    CHECK(rowsOf("caf\xE9\n") == (Rows {"caf\xC3\xA9"}));                 // Latin-1
    CHECK(rowsOf("") == (Rows {"! This file is empty."}));
    CHECK(rowsOf(std::string("a\0b", 3)) == (Rows {"! This file is not text."}));
    CHECK(rowsOf("\xFF\xFEh") == (Rows {"! Text in UTF-16 cannot be shown."}));
    TextPreview missing;
    CHECK(!missing.scan((root / "no-such-file").string(), {}, {}).ok && missing.rowCount() == 0);

    // a line too long for one row is cut between letters, and nothing of it is lost
    std::string longLine = "x";
    for (int i = 0; i < 10000; ++i) longLine += "\xE2\x82\xAC";
    const Rows cut = rowsOf(longLine + "\nend\n");
    std::string joined;
    for (std::size_t i = 0; i + 1 < cut.size(); ++i) {
        joined += cut[i];
        CHECK(cut[i].size() <= 4100 && (static_cast<unsigned char>(cut[i][0]) & 0xC0) != 0x80);
    }
    CHECK(joined == longLine && cut.back() == "end" && cut.size() == 9);
    CHECK(rowsOf(std::string(4096, 'a') + "\nb") == (Rows {std::string(4096, 'a'), "b"}));
    CHECK(rowsOf(std::string(4096, 'a') + "\r\nb") == (Rows {std::string(4096, 'a'), "b"}));

    // too big to keep in memory: rows come from the disk, also while the rest is still being read
    std::string big;
    const auto line = [](std::uint64_t i) { return "line " + std::to_string(i) + (i % 7 ? "" : std::string(200, '.')); };
    std::uint64_t lines = 0;
    while (big.size() < 66 * 1024 * 1024) big += line(lines++) + "\n";
    touch(file, big);
    TextPreview preview;
    int reports = 0;
    CHECK(preview.scan(file.string(), {}, [&] {
        ++reports;
        const std::uint64_t last = preview.rowCount() - 1;
        CHECK(preview.row(last) == line(last) && preview.row(0) == line(0));
    }).ok);
    CHECK(reports > 1 && preview.rowCount() == lines);
    for (const std::uint64_t i : {std::uint64_t(0), std::uint64_t(63), std::uint64_t(64), lines / 2, lines - 1}) CHECK(preview.row(i) == line(i));
    TextPreview stopped;
    CHECK(!stopped.scan(file.string(), [] { return true; }, {}).ok);
    fs::remove(file);

    // the rows a view holds: the same while reading inside them, others near their edge
    const RowWindow all = TextPreview::extended({}, 500);
    CHECK(all.first == 0 && all.count == 500 && TextPreview::windowFor(all, 499, 500) == all);
    const RowWindow start = TextPreview::extended({}, 1000000);
    CHECK(start.first == 0 && start.count == 20000 && TextPreview::extended(start, 2000000) == start);
    CHECK(TextPreview::windowFor(start, 0, 1000000) == start && TextPreview::windowFor(start, 17000, 1000000) == start);
    const RowWindow moved = TextPreview::windowFor(start, 18000, 1000000);
    CHECK(moved.first == 8000 && moved.count == 20000 && TextPreview::windowFor(moved, 18000, 1000000) == moved);
    CHECK((TextPreview::windowFor(moved, 9000, 1000000) == RowWindow {0, 20000}));
    CHECK((TextPreview::windowFor(start, 1000000, 1000000) == RowWindow {980000, 20000}));
}

static void testMimeTypes(const fs::path& root)
{
    const fs::path mime = root / "mime-data" / "mime";
    fs::create_directories(mime / "text");
    touch(mime / "globs2",
          "# a comment\n"
          "60:text/x-python:*.py\n50:text/x-python3:*.py\n"
          "50:text/x-qml:*.qml\n50:text/x-c++src:*.cpp\n50:text/x-csrc:*.c\n50:text/x-chdr:*.C:cs\n"
          "50:application/json:*.json\n50:application/schema+json:*.json\n50:application/gzip:*.gz\n50:application/x-compressed-tar:*.tar.gz\n"
          "50:text/vnd.trolltech.linguist:*.ts\n50:video/mp2t:*.ts\n50:application/x-tiled-tsx:*.tsx\n"
          "50:text/x-cmake:cmakelists.txt\n50:text/plain:*.txt\n10:text/x-makefile:makefile.*\n");
    touch(mime / "subclasses", "application/schema+json application/json\ntext/x-c++src text/x-csrc\ntext/x-python application/x-executable\ntext/x-python text/plain\n");
    touch(mime / "aliases", "application/x-yaml application/yaml\ntext/x-qmlfile text/x-qml\n");
    touch(mime / "generic-icons", "application/gzip:package-x-generic\n");
    touch(mime / "icons", "text/x-qml:custom-qml\n");
    touch(mime / "text" / "x-qml.xml", "<mime-type><comment xml:lang=\"de\">QML-Datei</comment><comment>Qt Markup &amp; Language file</comment></mime-type>");
    MimeTypes::useFolders({(root / "mime-data").string()});

    CHECK(MimeTypes::fromName("Main.qml") == "text/x-qml");
    CHECK(MimeTypes::fromName("main.CPP") == "text/x-c++src");            // case does not matter...
    CHECK(MimeTypes::fromName("old.C") == "text/x-chdr");                 // ...unless the list says so
    CHECK(MimeTypes::fromName("old.c") == "text/x-csrc");
    CHECK(MimeTypes::fromName("a.py") == "text/x-python");                // the heavier one
    CHECK(MimeTypes::fromName("a.tar.gz") == "application/x-compressed-tar");   // the longest extension
    CHECK(MimeTypes::fromName("a.b.gz") == "application/gzip");
    CHECK(MimeTypes::fromName("CMakeLists.txt") == "text/x-cmake");       // the whole name beats .txt
    CHECK(MimeTypes::isExactName("cmakelists.TXT") && !MimeTypes::isExactName("notes.txt"));
    CHECK(MimeTypes::fromName("Makefile.am") == "text/x-makefile");
    CHECK(MimeTypes::fromName("a.nothing").empty());
    CHECK(MimeTypes::fromName("a.json") == "application/json");           // a schema is a kind of JSON
    CHECK(MimeTypes::candidates("a.ts").size() == 2 && MimeTypes::fromName("a.ts").empty());
    CHECK(MimeTypes::fromName("a.tsx") == "text/x-typescript-jsx");

    const auto cpp = MimeTypes::chain("text/x-c++src");
    CHECK(cpp.size() == 3 && cpp[1] == "text/x-csrc" && cpp[2] == "text/plain");
    const auto python = MimeTypes::chain("text/x-python");
    CHECK(std::find(python.begin(), python.end(), "application/x-executable") == python.end());
    CHECK(MimeTypes::chain("application/x-yaml").front() == "application/yaml");
    const auto yaml = MimeTypes::related("application/yaml");
    CHECK(std::find(yaml.begin(), yaml.end(), "application/x-yaml") != yaml.end());

    CHECK(MimeTypes::description("text/x-qml") == "Qt Markup & Language file");
    CHECK(MimeTypes::description("text/x-qmlfile") == "Qt Markup & Language file");
    CHECK(MimeTypes::description("text/x-none").empty());

    // what a folder shows
    Entry entry = fileEntry("Main.qml");
    detectFileType(entry);
    CHECK(entry.category == FileCategory::Code && entry.typeName == "QML File");
    entry = fileEntry("CMakeLists.txt");
    detectFileType(entry);
    CHECK(entry.category == FileCategory::Code && entry.typeName != "Text File");
    entry = fileEntry("a.tar.gz");
    detectFileType(entry);
    CHECK(entry.category == FileCategory::Archive);
    entry = fileEntry("notes.txt");
    detectFileType(entry);
    CHECK(entry.category == FileCategory::Text);

    CHECK(fileTypeLabel("text/x-qml") == "QML");
    CHECK(fileTypeLabel("text/x-cmake") == "CMake");
    CHECK(fileTypeLabel("text/x-none") == "text/x-none");

    // opening goes by the name, whatever the content looks like
    const fs::path work = root / "opening";
    fs::create_directories(work);
    touch(work / "Main.qml", "import QtQuick\nItem {}\n");
    touch(work / "main.cpp", "int main() {}\n");
    touch(work / "script.ts", "function f(): void {}\n");
    if (!Process::findProgram("xdg-mime").empty()) {
        CHECK(DesktopApps::openingType((work / "Main.qml").string()) == "text/x-qml");
        CHECK(DesktopApps::openingType((work / "main.cpp").string()) == "text/x-c++src");
        CHECK(DesktopApps::openingType((work / "script.ts").string()) == "text/x-typescript");
        CHECK(DesktopApps::openingType(work.string()) == "inode/directory");
    }

    MimeTypes::useFolders({"/nonexistent"});                             // no list on this system: nothing breaks
    CHECK(MimeTypes::candidates("Main.qml").empty());
    CHECK(MimeTypes::chain("text/x-qml").size() == 2);
    entry = fileEntry("Main.qml");
    detectFileType(entry);
    CHECK(entry.category == FileCategory::Code);
    entry = fileEntry("a.unheard");
    detectFileType(entry);
    CHECK(entry.typeName == "UNHEARD File");
}

static void testTyping()
{
    FolderView view;
    std::vector<Entry> entries;
    for (const char* name : {"apple", "fennel", "ffmpeg", "fig", "fruit", "grape", "\xC3\xA9t\xC3\xA9", "\xC3\xA9" "clair"}) entries.push_back(fileEntry(name));
    view.setEntries(std::move(entries), {});

    const auto named = [&view](int row) { return row >= 0 ? view.at(row).name : std::string(); };
    const int fennel = view.findPrefix("fe", 0);

    // the same letter again goes on to the next name, however often, and comes round again
    CHECK(named(view.findTyped("f", -1)) == "fennel");
    CHECK(named(view.findTyped("ff", fennel)) == "ffmpeg");
    CHECK(named(view.findTyped("fff", fennel + 1)) == "fig");
    CHECK(named(view.findTyped("ffff", fennel + 2)) == "fruit");
    CHECK(named(view.findTyped("fffff", fennel + 3)) == "fennel");
    CHECK(named(view.findTyped("FF", fennel)) == "ffmpeg");              // Shift does not change the letter
    CHECK(named(view.findTyped("Ff", fennel)) == "ffmpeg");

    // other letters spell a name, and stay on it if it still fits
    CHECK(named(view.findTyped("fi", fennel)) == "fig");
    CHECK(named(view.findTyped("ffm", fennel + 1)) == "ffmpeg");
    CHECK(view.findTyped("fz", fennel) == -1);
    CHECK(view.findTyped("z", 0) == -1);

    // quick look steps to the next file of the same kind, over anything else, and stops at the ends
    FolderView pictures;
    std::vector<Entry> files;
    for (const char* name : {"a.png", "b.txt", "c.jpg", "d", "e.webp"}) files.push_back(fileEntry(name));
    pictures.setEntries(std::move(files), {});
    const auto picture = [&pictures](int row) { return row >= 0 ? pictures.at(row).name : std::string(); };
    const int a = pictures.findPrefix("a", 0);
    CHECK(picture(pictures.findSameKind(a, 1)) == "c.jpg");
    CHECK(picture(pictures.findSameKind(a + 2, 1)) == "e.webp");
    CHECK(picture(pictures.findSameKind(a + 4, -1)) == "c.jpg");
    CHECK(pictures.findSameKind(a + 4, 1) == -1);
    CHECK(pictures.findSameKind(a, -1) == -1);

    FolderView mixed;
    files.clear();
    for (const char* name : {"a.txt", "b.png", "c.cpp", "d.zip", "e.log"}) {
        files.push_back(fileEntry(name));
        detectFileType(files.back());
    }
    mixed.setEntries(std::move(files), {});
    CHECK(mixed.findSameKind(0, 1) == 2 && mixed.findSameKind(2, 1) == 4 && mixed.findSameKind(4, -1) == 2);
    CHECK(mixed.findSameKind(1, 1) == -1 && mixed.findSameKind(3, 1) == -1 && mixed.findSameKind(-1, 1) == -1);
    CHECK(std::string(previewKindName(previewKind(FileCategory::Code))) == "text");
    CHECK(std::string(previewKindName(previewKind(FileCategory::Archive))).empty());

    // a letter of more than one byte is still one letter
    const int first = view.findPrefix("\xC3\xA9", 0);
    CHECK(first >= 0);
    const std::string other = named(view.findTyped("\xC3\xA9\xC3\xA9", first));
    CHECK(other != named(first) && other.rfind("\xC3\xA9", 0) == 0);

    // the last row goes round to the first
    CHECK(named(view.findTyped("a", view.count() - 1)) == "apple");
    CHECK(view.findTyped("", 0) == -1);

    FolderView empty;
    CHECK(empty.findTyped("a", -1) == -1);
}

static void testUpdate(const fs::path& root)
{
    CHECK(Update::isVersion("1.1") && Update::isVersion("2.0.3") && Update::isVersion("10"));
    CHECK(!Update::isVersion("") && !Update::isVersion("1.") && !Update::isVersion(".1") && !Update::isVersion("1..2"));
    CHECK(!Update::isVersion("1.1-rc1") && !Update::isVersion("1.1 ") && !Update::isVersion("v1.1"));

    CHECK(Update::isNewer("1.1", "1.0"));
    CHECK(Update::isNewer("1.10", "1.9"));                               // numbers, not text
    CHECK(Update::isNewer("2.0", "1.99.99"));
    CHECK(Update::isNewer("1.0.1", "1.0"));
    CHECK(Update::isNewer("1.0", "0.0-dev"));
    CHECK(!Update::isNewer("1.0", "1.0"));
    CHECK(!Update::isNewer("1.0.0", "1.0"));
    CHECK(!Update::isNewer("1.0", "1.1"));                               // never backwards
    CHECK(!Update::isNewer("1.2-rc1", "1.0"));

    const std::string a(64, 'a'), b(64, 'b');
    const std::string good = "ChaoticFiles update manifest 1\nversion 1.1\n"
                             "tarball ChaoticFiles-1.1-linux-x86_64.tar.xz " + a + "\n"
                             "appimage ChaoticFiles-1.1-x86_64.AppImage " + b + "\n";
    const auto manifest = Update::parseManifest(good);
    CHECK(manifest && manifest->version == "1.1" && manifest->tarballHash == a && manifest->appImageHash == b);
    CHECK(manifest && manifest->tarball == "ChaoticFiles-1.1-linux-x86_64.tar.xz");

    const auto without = [&good](const std::string& from, const std::string& to) {
        std::string text = good;
        text.replace(text.find(from), from.size(), to);
        return Update::parseManifest(text);
    };
    CHECK(!without("ChaoticFiles update manifest 1", "ChaoticNotepad update manifest 1"));
    CHECK(!without("version 1.1", "version 1.1-beta"));
    CHECK(!without("version 1.1", "version 1.2"));                       // names no longer match the version
    CHECK(!without("ChaoticFiles-1.1-linux-x86_64.tar.xz", "../../evil.tar.xz"));
    CHECK(!without("ChaoticFiles-1.1-x86_64.AppImage", "evil.AppImage"));
    CHECK(!without(a, "short"));
    CHECK(!without(b, std::string(64, 'G')));
    CHECK(!Update::parseManifest(good + "extra line\n"));
    CHECK(!Update::parseManifest(""));

    // RFC 8032, test 2: Ed25519 itself, so a change of library or key format can't pass unnoticed
    const std::string key = "3d4017c3e843895a92b70aa74d1b7ebc9c982ccf2ec4968cc0cd55f12af4660c";
    std::string signature;
    const std::string hex = "92a009a9f0d4cab8720e820b5f642540a2b27b5416503f8fb3762223ebdb69da"
                            "085ac1e43e15996e458f3613d0f11d8c387b2eaeb4302aeeb00d291612bb0c00";
    for (std::size_t at = 0; at < hex.size(); at += 2) signature.push_back(static_cast<char>(std::stoi(hex.substr(at, 2), nullptr, 16)));
    const std::string message = "\x72";
    CHECK(Update::signatureIsValid(message, signature, key));
    CHECK(!Update::signatureIsValid("\x73", signature, key));            // another message
    std::string changed = signature;
    changed[0] = static_cast<char>(changed[0] ^ 1);
    CHECK(!Update::signatureIsValid(message, changed, key));             // a changed signature
    CHECK(!Update::signatureIsValid(message, signature, std::string(64, '0')));   // another key
    CHECK(!Update::signatureIsValid(message, signature.substr(1), key)); // a short one
    CHECK(!Update::signatureIsValid(message, "", key));
    CHECK(!Update::signatureIsValid(message, signature, "not hex"));

    const std::string next = "ChaoticFiles-1.1-x86_64.AppImage";
    CHECK(Update::appImageTarget("/apps/ChaoticFiles-1.0-x86_64.AppImage", "1.0", next) == "/apps/" + next);
    CHECK(Update::appImageTarget("/apps/ChaoticFiles.AppImage", "1.0", next) == "/apps/ChaoticFiles.AppImage");   // the user's own name stays
    CHECK(Update::appImageTarget("/apps/ChaoticFiles-0.9-x86_64.AppImage", "1.0", next) == "/apps/ChaoticFiles-0.9-x86_64.AppImage");

    const std::string script = Update::installScript();
    CHECK(script.rfind("#!/bin/sh", 0) == 0);
    CHECK(script.find("kill -0") == std::string::npos);                  // a zombie still counts as alive

    const std::string lock = (root / "instances.lock").string();
    CHECK(Update::holdInstanceLock(lock));
    CHECK(!Update::otherInstancesRunning());
    const int other = open(lock.c_str(), O_RDWR);
    CHECK(other >= 0 && flock(other, LOCK_SH | LOCK_NB) == 0);
    CHECK(Update::otherInstancesRunning());
    close(other);
    CHECK(!Update::otherInstancesRunning());
}

static void testPhoneUpdate(const fs::path& root)
{
    const std::string folder = (root / "phoneupdate").string();
    fs::create_directories(folder);
    const std::string body = "a new app";
    PhoneUpdate::Release release {"1.2", "What's new", "App-1.2-arm64.apk", "https://example.org/App.apk",
                                  static_cast<std::int64_t>(body.size()), "sha256:" + Hashing::hashText("SHA-256", body)};
    CHECK(PhoneUpdate::isPhoneFile("App.apk") && !PhoneUpdate::isPhoneFile("App.AppImage") && !PhoneUpdate::isPhoneFile("../App.apk"));
    CHECK(Update::isOffered("1.2", "1.1", "") && !Update::isOffered("1.2", "1.1", "1.2") && Update::isOffered("1.3", "1.1", "1.2"));

    // at the start: only a newer one that was not skipped and has a file; by hand: also a skipped one
    const auto shows = [&release](bool byHand, const std::string& running, const std::string& skipped, bool file) {
        PhoneUpdate update(running);
        PhoneUpdate::Release it = release;
        if (!file) it.url.clear();
        return update.startCheck(byHand) && update.found(it, skipped);
    };
    CHECK(shows(false, "1.1", "", true) && !shows(false, "1.2", "", true) && !shows(false, "1.1", "1.2", true) && !shows(false, "1.1", "", false));
    CHECK(shows(true, "1.1", "1.2", true) && shows(true, "1.1", "", false) && !shows(true, "1.2", "", true));

    PhoneUpdate update("1.1");
    CHECK(!update.start("") && !update.start("1.1") && update.checksAtStart(true) && !update.checksAtStart(false));
    CHECK(update.startCheck(true) && update.checkButton() == "Checking…" && !update.startCheck(true));
    CHECK(update.found(release, "") && update.checkButton() == "Show update");
    CHECK(update.title() == "Update available" && update.mainButton() == "Update" && update.offersSkip() && !update.offersPage());

    CHECK(!update.startDownload("") && !update.error().empty() && update.mainButton() == "Try again" && update.offersPage());
    CHECK(update.startDownload(folder) && update.error().empty() && update.closeButton() == "Cancel" && update.needsDownload());
    CHECK(update.target() == folder + "/1.2-App-1.2-arm64.apk");
    touch(update.part(), body.substr(0, 4));
    CHECK(update.resumeFrom() == 4 && update.progress(4) && update.percent() == 44 && !update.progress(4));
    update.cancel();
    CHECK(!update.downloading() && fs::exists(update.part()));                      // goes on from there next time
    update.downloaded("");
    CHECK(update.next(true, true) == PhoneUpdate::Next::Wait);                      // cancelled: never installed
    CHECK(PhoneUpdate::bodyOf(206, 4) == PhoneUpdate::Body::Append && PhoneUpdate::bodyOf(200, 4) == PhoneUpdate::Body::StartOver);
    CHECK(PhoneUpdate::bodyOf(200, 0) == PhoneUpdate::Body::Append && PhoneUpdate::bodyOf(404, 0) == PhoneUpdate::Body::Ignore);

    // damaged: refused and removed, also a finished file from an earlier start
    const auto finish = [&release](const std::string& target) { return PhoneUpdate::finish(target, release.size, release.digest, {}); };
    CHECK(update.startDownload(folder));
    touch(update.part(), "a bad app");
    CHECK(!update.needsDownload() && !finish(update.target()).empty() && !fs::exists(update.target()) && !fs::exists(update.part()));
    touch(update.target(), "short");
    CHECK(!finish(update.target()).empty() && !fs::exists(update.target()));
    touch(update.part(), body);
    CHECK(finish(update.target()).empty() && fs::exists(update.target()) && !update.needsDownload());

    update.downloaded("");
    CHECK(update.next(false, true) == PhoneUpdate::Next::Wait);                     // not on screen
    CHECK(update.next(true, false) == PhoneUpdate::Next::Wait && update.mainStep() == PhoneUpdate::Step::OpenPermission);
    CHECK(update.next(true, true) == PhoneUpdate::Next::Install && update.file() == update.target());
    update.handedOver();
    update.cancel();                                                                // the window closes for the installer
    CHECK(!update.screenChanged(true) && !update.screenChanged(false) && update.screenChanged(true));
    CHECK(update.title() == "The update didn't finish" && update.offersPage() && update.mainButton() == "Try again");

    PhoneUpdate later("1.1");
    CHECK(later.start("1.2") && later.checksAtStart(false) && later.mainStep() == PhoneUpdate::Step::OpenPage);
    release.digest.clear();
    CHECK(later.startCheck(false) && later.found(release, "1.2") && !later.startDownload(folder) && !later.error().empty());

    touch(fs::path(folder) / "1.10-App.apk.part", "x");
    PhoneUpdate::removeOldFiles(folder, "1.2");
    CHECK(!fs::exists(update.target()) && fs::exists(fs::path(folder) / "1.10-App.apk.part"));
}

static void testUpdateWindows(const fs::path& root)
{
    const std::string folder = (root / "windows").string();
    fs::create_directories(folder);

    // a refused look at the lock must not lose it: the next window would think it was alone
    const std::string lock = folder + "/instances.lock";
    CHECK(Update::holdInstanceLock(lock));
    CHECK(!Update::otherInstancesRunning());
    const int other = open(lock.c_str(), O_RDWR);
    CHECK(flock(other, LOCK_SH | LOCK_NB) == 0);
    CHECK(Update::otherInstancesRunning());
    close(other);
    const int third = open(lock.c_str(), O_RDWR);
    CHECK(flock(third, LOCK_EX | LOCK_NB) != 0);
    close(third);
    CHECK(!Update::otherInstancesRunning());

    // another program's window counts; one that ended while a part of it hangs does not, though it keeps the lock
    int ready[2], end[2];
    CHECK(pipe(ready) == 0 && pipe(end) == 0);
    const pid_t child = fork();
    if (child == 0) {
        flock(open(lock.c_str(), O_RDWR), LOCK_SH | LOCK_NB);
        pthread_t hanging;
        pthread_create(&hanging, nullptr, [](void*) -> void* { sleep(30); _exit(0); }, nullptr);
        char go = 'r';
        if (write(ready[1], &go, 1) != 1 || read(end[0], &go, 1) != 1) _exit(1);
        syscall(SYS_exit, 0);                        // only this thread
    }
    char byte = 'e';
    CHECK(read(ready[0], &byte, 1) == 1);
    CHECK(Update::isRunning(child) && Update::otherInstancesRunning());
    const std::string childStage = folder + "/childstage";
    fs::create_directories(childStage);
    Update::claimStage(childStage, child);
    CHECK(Update::stageOwner(childStage) == child);
    CHECK(write(end[1], &byte, 1) == 1);
    for (int tries = 0; tries < 200 && Update::isRunning(child); ++tries) usleep(10000);
    const int check = open(lock.c_str(), O_RDWR);
    flock(check, LOCK_SH | LOCK_NB);
    CHECK(Update::otherInstancesRunning());          // a running one besides the dead one
    close(check);
    CHECK(kill(child, 0) == 0 && !Update::isRunning(child));
    CHECK(!Update::otherInstancesRunning());
    CHECK(Update::stageOwner(childStage) == 0);
    kill(child, SIGKILL);
    waitpid(child, nullptr, 0);
    for (const int pipeEnd : {ready[0], ready[1], end[0], end[1]}) close(pipeEnd);
    CHECK(!Update::isRunning(999999999) && Update::isRunning(getpid()));

    // the update's folder belongs to the window getting it, while that window runs
    const std::string stage = folder + "/stage";
    fs::create_directories(stage);
    CHECK(Update::stageOwner(stage) == 0);
    Update::claimStage(stage, getpid());
    CHECK(Update::stageOwner(stage) == getpid());
    Update::claimStage(stage, getppid());            // a running program, but not a window: no lock held
    CHECK(Update::stageOwner(stage) == 0);
    const int window = open(lock.c_str(), O_RDWR);
    CHECK(flock(window, LOCK_SH | LOCK_NB) == 0);    // now another window is open too
    CHECK(Update::stageOwner(stage) == getppid());
    close(window);
    Update::claimStage(stage, 999999999);            // a window that is gone
    CHECK(Update::stageOwner(stage) == 0);

    // a request needs renewing, so a crashed window can't close others later
    CHECK(Update::closeRequester(folder) == 0);
    Update::askWindowsToClose(folder, 111);
    CHECK(Update::closeRequester(folder) == 111);
    const fs::path request = fs::path(folder) / "update-closing";
    fs::last_write_time(request, fs::last_write_time(request) - std::chrono::seconds(Update::kCloseRequestLifetimeSeconds + 1));
    CHECK(Update::closeRequester(folder) == 0);
    Update::askWindowsToClose(folder, 111);
    CHECK(Update::closeRequester(folder) == 111);

    // two windows asked at once: only the one still asking can take it back
    Update::askWindowsToClose(folder, 222);
    Update::stopAskingWindowsToClose(folder, 111);
    CHECK(Update::closeRequester(folder) == 222);
    Update::stopAskingWindowsToClose(folder, 222);
    CHECK(Update::closeRequester(folder) == 0);

    // the tabs of each window, once, with a line break in a name
    CHECK(Update::takeRememberedWindows(folder).empty());
    Update::rememberWindow(folder, 5, {"/a b", "/line\nbreak", "--tab=1"});
    Update::rememberWindow(folder, 6, {"/c", "--tab=0"});
    auto windows = Update::takeRememberedWindows(folder);
    CHECK(windows.size() == 2);
    std::sort(windows.begin(), windows.end());
    CHECK(windows[0] == (std::vector<std::string> {"/a b", "/line\nbreak", "--tab=1"}));
    CHECK(windows[1] == (std::vector<std::string> {"/c", "--tab=0"}));
    CHECK(Update::takeRememberedWindows(folder).empty());
}

static void testAlbumArt(const fs::path& root)
{
    const auto number = [](std::uint32_t value, int count) {
        std::string out;
        for (int i = count - 1; i >= 0; --i) out += static_cast<char>((value >> (8 * i)) & 0xff);
        return out;
    };
    const auto syncSafe = [](std::uint32_t value) {
        std::string out;
        for (int shift : {21, 14, 7, 0}) out += static_cast<char>((value >> shift) & 0x7f);
        return out;
    };
    const auto file = [&root](const std::string& content) {
        const auto path = root / "art-sample";
        std::ofstream(path, std::ios::binary) << content;
        return path.string();
    };
    const auto flacBlock = [&](int kind, bool last, const std::string& body) {
        return std::string(1, static_cast<char>(kind | (last ? 0x80 : 0))) + number(static_cast<std::uint32_t>(body.size()), 3) + body;
    };
    const auto flacPicture = [&](int type, const std::string& image) {
        return number(static_cast<std::uint32_t>(type), 4) + number(10, 4) + "image/jpeg" + number(2, 4) + "hi"
             + number(1, 4) + number(1, 4) + number(24, 4) + number(0, 4) + number(static_cast<std::uint32_t>(image.size()), 4) + image;
    };
    const auto id3 = [&](int version, const std::string& frames) {
        const auto size = static_cast<std::uint32_t>(frames.size());
        return std::string("ID3") + static_cast<char>(version) + std::string(2, '\0') + syncSafe(size) + frames + "\xff\xfb audio";
    };
    const auto apic = [&](int version, int type, const std::string& description, const std::string& image, int encoding = 0) {
        const std::string body = std::string(1, static_cast<char>(encoding)) + std::string("image/jpeg\0", 11)
                               + static_cast<char>(type) + description + image;
        const auto size = static_cast<std::uint32_t>(body.size());
        return "APIC" + (version == 4 ? syncSafe(size) : number(size, 4)) + std::string(2, '\0') + body;
    };
    const std::string flac = "fLaC" + flacBlock(0, false, std::string(34, 'x'));
    const std::string zero(1, '\0');

    // FLAC, past other blocks, and the front cover before anything else
    auto art = AlbumArt::read(file(flac + flacBlock(6, false, flacPicture(4, "BACK")) + flacBlock(1, false, "pad")
                                   + flacBlock(6, true, flacPicture(3, "FRONT")) + "audio"));
    CHECK(art.understood && art.picture == "FRONT");
    art = AlbumArt::read(file(flac + flacBlock(6, true, flacPicture(4, "BACK"))));
    CHECK(art.understood && art.picture == "BACK");
    art = AlbumArt::read(file(flac + flacBlock(1, true, "pad")));
    CHECK(art.understood && art.picture.empty());

    // ID3 versions, with a description, and UTF-16 whose text has zero bytes in it
    art = AlbumArt::read(file(id3(3, "TIT2" + number(2, 4) + std::string(2, '\0') + "ab" + apic(3, 3, "cover" + zero, "PICTURE"))));
    CHECK(art.understood && art.picture == "PICTURE");
    art = AlbumArt::read(file(id3(4, apic(4, 4, zero, "BACK") + apic(4, 3, zero, "FRONT") + std::string(20, '\0'))));
    CHECK(art.understood && art.picture == "FRONT");
    art = AlbumArt::read(file(id3(3, apic(3, 3, std::string("\xff\xfe" "a\0\0\0", 6), std::string("\xff\xd8PIC", 5), 1))));
    CHECK(art.understood && art.picture == std::string("\xff\xd8PIC", 5));
    const std::string pic = "PIC" + number(9, 3) + std::string(1, '\0') + "JPG\x03" + zero + "IMG";
    art = AlbumArt::read(file(id3(2, pic)));
    CHECK(art.understood && art.picture == "IMG");

    // no picture, known for certain, so no need for ffmpeg
    CHECK(AlbumArt::read(file(id3(3, "TIT2" + number(2, 4) + std::string(2, '\0') + "ab"))).understood);
    CHECK(AlbumArt::read(file("\xff\xfb\x90 plain mp3 audio")).understood);

    // what this can't read goes to ffmpeg, and damaged files stop safely wherever they end
    CHECK(!AlbumArt::read(file("OggS and more bytes after it")).understood);
    CHECK(!AlbumArt::read("/nope").understood);
    const std::string flagged = "APIC" + number(20, 4) + zero + std::string(1, '\x01') + std::string(20, 'x');
    CHECK(!AlbumArt::read(file(id3(3, flagged))).understood);
    const std::string whole = id3(4, apic(4, 3, "text" + zero, "PICTURE"));
    const std::string wholeFlac = flac + flacBlock(6, true, flacPicture(3, "PICTURE"));
    for (const std::string* sample : {&whole, &wholeFlac})
        for (std::size_t size = 0; size < sample->size(); ++size) {
            const auto cut = AlbumArt::read(file(sample->substr(0, size)));
            CHECK(cut.picture.empty() || cut.picture.size() <= 7);
        }

    fs::create_directories(root / "album");
    std::ofstream(root / "album" / "song.flac");
    CHECK(AlbumArt::coverBeside((root / "album" / "song.flac").string()).empty());
    std::ofstream(root / "album" / "Front.png");
    std::ofstream(root / "album" / "COVER.JPG");
    CHECK(AlbumArt::coverBeside((root / "album" / "song.flac").string()) == (root / "album" / "COVER.JPG").string());
}

static void testThumbnails(const fs::path& root)
{
    setenv("XDG_CACHE_HOME", (root / "cache").c_str(), 1);
    // the name the thumbnail specification gives: the MD5 of the file's URL
    CHECK(Thumbnails::cachePath("/tmp/a b.png") == (root / "cache" / "thumbnails" / "large").string() + "/"
          + Hashing::hashText("MD5", "file:///tmp/a%20b.png") + ".png");
    CHECK(Thumbnails::ensureCacheFolder() && fs::is_directory(root / "cache" / "thumbnails" / "large"));
    CHECK(!Thumbnails::generate("/nope", "other", (root / "x.png").string(), 256, {}));
    CHECK(Thumbnails::failPath("/tmp/a b.png").find("/thumbnails/fail/chaoticfiles/") != std::string::npos);
    CHECK(fs::is_directory(root / "cache" / "thumbnails" / "fail" / "chaoticfiles"));

    if (Thumbnails::canMakeAlbumArt()) {
        const fs::path music = root / "album art";
        fs::create_directories(music);
        const auto output = (root / "art.png").string();
        const auto makePicture = [](const fs::path& file) {
            return Process::run({"ffmpeg", "-y", "-loglevel", "error", "-f", "lavfi", "-i", "color=red:s=64x64", "-frames:v", "1",
                                 file.string()}).exitCode == 0;
        };

        // nothing inside the song and nothing beside it
        { std::ofstream song(music / "song.mp3"); song << "not really a song"; }
        CHECK(!Thumbnails::generate((music / "song.mp3").string(), "audio", output, 256, {}));

        // a cover in the folder, whatever its capitals
        CHECK(makePicture(music / "Folder.JPG"));
        fs::remove(output);
        CHECK(Thumbnails::generate((music / "song.mp3").string(), "audio", output, 256, {}) && fs::file_size(output) > 0);

        // a picture inside the song comes first
        CHECK(makePicture(root / "inside.png"));
        CHECK(Process::run({"ffmpeg", "-y", "-loglevel", "error", "-f", "lavfi", "-i", "anullsrc=d=0.1", "-i", (root / "inside.png").string(),
                            "-map", "0", "-map", "1", "-disposition:v", "attached_pic", (music / "tagged.flac").string()}).exitCode == 0);
        fs::remove(music / "Folder.JPG");
        fs::remove(output);
        CHECK(Thumbnails::generate((music / "tagged.flac").string(), "audio", output, 256, {}) && fs::file_size(output) > 0);
    }
}

int main()
{
    if (!hideRealTrashes()) {
        std::printf("The Trash of a real disk can't be hidden from the tests, so they did not run.\n");
        return 2;
    }
    char pattern[] = "/tmp/chaoticfiles-tests-XXXXXX";
    const char* made = mkdtemp(pattern);
    if (!made) return 2;
    const fs::path root = made;

    testNaturalOrder();
    testSorting();
    testFileTypes();
    testMimeTypes(root);
    testTyping();
    testUpdate(root);
    testPhoneUpdate(root);
    testFormat();
    testHistory();
    testPathBar();
    testPlaces();
    testFolderView();
    testTabs();
    testDirectory(root);
    testLister(root);
    testWatcher(root);
    testTrash(root);
    testHashing(root);
    testPermissions();
    testProperties(root);
    testContent(root);
    testProcess();
    testFileOps(root);
    testTransfer(root);
    testTimeLeft();
    testUndo();
    testArchives(root);
    testApps();
    testDefaultApps(root);
    testDropTargets();
    testFolderIconList(root);
    testFolderIcons(root);
    testFolderViews(root);
    testSearch(root);
    testSearchInside(root);
    testDiskUsage(root);
    testRecent(root);
    testShortcuts();
    testDrives();
    testNetwork();
    testSavedServers(root);
    testWebDav(root);
    testPdfAndMediaPreview();
    testZoom();
    testTextPreview(root);
    testPhones();
    testUpdateWindows(root);
    testAlbumArt(root);
    testThumbnails(root);

    fs::remove_all(root);
    if (failures == 0) std::printf("All backend tests passed.\n");
    return failures == 0 ? 0 : 1;
}
