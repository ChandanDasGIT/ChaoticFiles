#pragma once
#include "entry/entry.h"
#include "fileops/fileops.h"
#include "webdav/http.h"

#include <functional>
#include <string>
#include <vector>

// Folders on WebDAV servers, for a system without gvfs. A connected server is the folder /webdav/<host>/<its path>,
// and FileOps, Transfer, listDirectory and the search know what to do with a path in it. With no server connected,
// no path is one of these.
namespace WebDav {

struct Server {
    std::string uri;                 // davs://host/folder
    std::string path;                // /webdav/host/folder
    std::string name;
};

struct Listing {
    Outcome outcome;
    std::vector<Entry> entries;
};

using Cancelled = std::function<bool()>;
using Progress = std::function<void(std::uint64_t)>;

void setTransport(HttpTransport transport);
// When to look, after a cancelled upload, whether the server put a part of the file there after all, to delete it.
void setLeftoverChecks(const std::vector<int>& milliseconds);

Outcome connect(const std::string& uri, const std::string& user, const std::string& password, const Cancelled& cancelled);
Outcome disconnect(const std::string& uri);
std::vector<Server> servers();

bool isRemote(const std::string& path);
bool isRoot(const std::string& path);
bool sameServer(const std::string& a, const std::string& b);
std::string serverName(const std::string& path);
std::string onlyServer();                              // its folder, or empty if there are none or several
bool canUpload(const std::vector<std::string>& paths);  // they are on this device, and there is a server to send them to
std::string address(const std::string& path);           // https://host/folder/file

// `keep` is for a folder that is shown: known() and the previews go by it.
Listing list(const std::string& folder, const Cancelled& cancelled = {}, bool keep = true);
bool known(const std::string& path, Entry& entry);      // as in the last listing of its folder, without asking the server
Outcome exists(const std::string& path, bool& found);

// None of these replaces anything unless `replace` says so.
Outcome createFolder(const std::string& path);
Outcome createFile(const std::string& path);
Outcome remove(const std::string& path, const Cancelled& cancelled = {});   // with everything in it
Outcome move(const std::string& from, const std::string& to, bool replace = false, const Cancelled& cancelled = {});
Outcome copy(const std::string& from, const std::string& to, bool replace = false, const Cancelled& cancelled = {});
Outcome download(const std::string& path, const std::string& file, const Progress& progress, const Cancelled& cancelled);
// These bytes only. Fails if the server can only send whole files.
Outcome readPart(const std::string& path, std::uint64_t offset, std::uint64_t length, std::string& data, const Cancelled& cancelled);
Outcome upload(const std::string& file, const std::string& path, bool replace, const Progress& progress, const Cancelled& cancelled);

// A file on the disk with this content: the file itself, or a copy of the one on the server. `progress` is only
// called, first with 0, if it has to be downloaded.
Outcome localCopy(const std::string& path, std::string& file, const std::function<void(double)>& progress, const Cancelled& cancelled);
bool isAtHand(const std::string& path, std::string& file);       // that file, if nothing has to be downloaded for it
std::string copiesFolder();                             // where copies are kept until the app starts again
void clearCopies();

} // namespace WebDav
