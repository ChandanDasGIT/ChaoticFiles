#include "webdav/webdav.h"

#include "foldericons/foldericons.h"
#include "pathbar/pathbar.h"
#include "webdav/davlisting.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <thread>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace {

constexpr const char* kFolder = "/webdav/";
constexpr int kAnswerMs = 15000;                 // a small question
constexpr int kDataMs = 120000;                  // a server may take its time to put a big file away
constexpr std::size_t kKeptListings = 16;

struct Connection {
    WebDav::Server server;
    std::string base;                            // https://host:port
    std::string prefix;                          // /webdav/host:port
    std::string user, password;
};

std::mutex lock;
std::vector<Connection> connections;
std::map<std::string, std::vector<Entry>> listings;
HttpTransport transport;

// a cancelled upload whose first part the server may still put there later
struct Leftover {
    std::mutex gate;
    std::atomic<bool> ours {true};               // nothing else was put there since
};
std::map<std::string, std::shared_ptr<Leftover>> leftovers;
std::vector<int> leftoverChecksMs {2000, 10000};     // after the cancel

bool isInside(const std::string& path, const std::string& folder)
{
    return path == folder || path.rfind(folder + "/", 0) == 0;
}

bool find(const std::string& path, Connection& found)
{
    std::lock_guard guard(lock);
    for (const Connection& connection : connections) {
        if (!isInside(path, connection.server.path)) continue;
        found = connection;
        return true;
    }
    return false;
}

std::string addressOn(const Connection& connection, const std::string& path)
{
    return connection.base + DavListing::escaped(path.substr(connection.prefix.size()));
}

HttpResponse send(HttpRequest request)
{
    HttpTransport carrier;
    {
        std::lock_guard guard(lock);
        carrier = transport;
    }
    if (!carrier) return {0, {}, HttpFailure::Other};
    if (request.silenceMs == 0) request.silenceMs = kAnswerMs;
    return carrier(request);
}

HttpRequest requestFor(const Connection& connection, const std::string& method, const std::string& path)
{
    HttpRequest request;
    request.method = method;
    request.url = addressOn(connection, path);
    request.user = connection.user;
    request.password = connection.password;
    return request;
}

HttpRequest question(const Connection& connection, const std::string& folder, const char* depth)
{
    HttpRequest request = requestFor(connection, "PROPFIND", folder);
    request.headers = {{"Depth", depth}, {"Content-Type", "application/xml; charset=utf-8"}};
    request.body = "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<propfind xmlns=\"DAV:\"><prop>"
                   "<resourcetype/><getcontentlength/><getlastmodified/></prop></propfind>";
    return request;
}

Outcome outcomeOf(const HttpResponse& response, const std::string& name)
{
    const std::string quoted = "\"" + name + "\"";
    switch (response.failure) {
    case HttpFailure::None: break;
    case HttpFailure::Cancelled: return {false, "Cancelled."};
    case HttpFailure::NoServer: return {false, "The server was not found. Check the address and the network."};
    case HttpFailure::Refused: return {false, "The server does not accept the connection."};
    case HttpFailure::Silence: return {false, "The server did not answer in time."};
    case HttpFailure::Certificate: return {false, "The server's certificate is not trusted, so the connection is not safe."};
    case HttpFailure::LocalFile: return {false, quoted + " could not be read or written on this device."};
    case HttpFailure::Other: return {false, "The connection to the server broke off."};
    }
    if (response.status == 207) return {false, "The server could not do this for everything in " + quoted + "."};
    if (response.status >= 200 && response.status < 300) return {};
    if (response.status >= 300 && response.status < 400) return {false, "The server sends this address on to another one. Use that one instead."};
    switch (response.status) {
    case 401: return {false, "The user name or the password is wrong."};
    case 403: return {false, "The server does not allow this for " + quoted + "."};
    case 404: return {false, quoted + " is not on the server."};
    case 405: return {false, "The server cannot do this with " + quoted + "."};
    case 409: return {false, "The folder for " + quoted + " is not on the server."};
    case 412: return {false, quoted + " already exists."};
    case 413: return {false, quoted + " is too big for the server."};
    case 423: return {false, quoted + " is in use on the server."};
    case 507: return {false, "There is no space left on the server."};
    default: return {false, "The server answered with error " + std::to_string(response.status) + "."};
    }
}

Outcome notConnected() { return {false, "The server is not connected."}; }

void forgetListing(const std::string& path)
{
    std::lock_guard guard(lock);
    listings.erase(PathBar::parent(path));
    std::erase_if(listings, [&](const auto& listing) { return isInside(listing.first, path); });
}

Outcome simple(const std::string& method, const std::string& path, const WebDav::Cancelled& cancelled = {})
{
    Connection connection;
    if (!find(path, connection)) return notConnected();
    HttpRequest request = requestFor(connection, method, path);
    request.cancelled = cancelled;
    if (method == "DELETE") request.silenceMs = kDataMs;
    const HttpResponse response = send(request);
    forgetListing(path);
    if (method == "MKCOL" && response.status == 405) return {false, "\"" + PathBar::baseName(path) + "\" already exists."};
    return outcomeOf(response, PathBar::baseName(path));
}

// Something new goes to this path, so whatever is there from now on is not a leftover.
void claim(const std::string& path)
{
    std::shared_ptr<Leftover> leftover;
    {
        std::lock_guard guard(lock);
        const auto found = leftovers.find(path);
        if (found == leftovers.end()) return;
        leftover = found->second;
        leftovers.erase(found);
    }
    leftover->ours = false;
    std::lock_guard finished(leftover->gate);
}

bool isPartOf(const std::string& path, std::uint64_t fullSize, const Leftover& leftover)
{
    Connection connection;
    if (!find(path, connection)) return false;
    HttpRequest request = question(connection, path, "0");
    request.cancelled = [&leftover] { return !leftover.ours; };
    const HttpResponse response = send(request);
    if (response.failure != HttpFailure::None || response.status != 207) return false;
    const auto items = DavListing::parse(response.body);
    return items.size() == 1 && !items.front().folder && items.front().size < fullSize;
}

void removeLeftoverLater(const std::string& path, std::uint64_t fullSize)
{
    auto leftover = std::make_shared<Leftover>();
    std::vector<int> checks;
    {
        std::lock_guard guard(lock);
        leftovers[path] = leftover;
        checks = leftoverChecksMs;
    }
    std::thread([path, fullSize, leftover, checks, start = std::chrono::steady_clock::now()] {
        for (const int after : checks) {
            std::this_thread::sleep_until(start + std::chrono::milliseconds(after));
            std::lock_guard busy(leftover->gate);
            if (!leftover->ours) return;
            if (isPartOf(path, fullSize, *leftover) && leftover->ours) simple("DELETE", path);
        }
        std::lock_guard guard(lock);
        const auto found = leftovers.find(path);
        if (found != leftovers.end() && found->second == leftover) leftovers.erase(found);
    }).detach();
}

Outcome relocate(const std::string& method, const std::string& from, const std::string& to, bool replace, const WebDav::Cancelled& cancelled)
{
    Connection connection;
    if (!find(from, connection) || !isInside(to, connection.server.path)) return notConnected();
    claim(to);
    HttpRequest request = requestFor(connection, method, from);
    request.headers = {{"Destination", addressOn(connection, to)}, {"Overwrite", replace ? "T" : "F"}};
    request.silenceMs = kDataMs;
    request.cancelled = cancelled;
    const HttpResponse response = send(request);
    forgetListing(from);
    forgetListing(to);
    const Outcome outcome = outcomeOf(response, PathBar::baseName(response.status == 412 ? to : from));
    if (outcome.ok && method == "MOVE") FolderIcons::moved(from, to);
    else if (outcome.ok) FolderIcons::copied(from, to);
    return outcome;
}

void setModified(const std::string& file, std::int64_t modified)
{
    if (modified <= 0) return;
    const timespec times[2] {{0, UTIME_OMIT}, {static_cast<time_t>(modified), 0}};
    utimensat(AT_FDCWD, file.c_str(), times, 0);
}

} // namespace

namespace WebDav {

void setLeftoverChecks(const std::vector<int>& milliseconds)
{
    std::lock_guard guard(lock);
    leftoverChecksMs = milliseconds;
}

void setTransport(HttpTransport carrier)
{
    std::lock_guard guard(lock);
    transport = std::move(carrier);
}

Outcome connect(const std::string& uri, const std::string& user, const std::string& password, const Cancelled& cancelled)
{
    const auto colon = uri.find("://");
    const std::string scheme = uri.substr(0, colon);
    if (colon == std::string::npos || (scheme != "davs" && scheme != "dav"))
        return {false, "Only WebDAV servers can be opened here. Their addresses start with https:// or http://."};
    const auto slash = uri.find('/', colon + 3);
    std::string host = uri.substr(colon + 3, slash == std::string::npos ? slash : slash - colon - 3);
    Connection connection;
    connection.user = user;
    connection.password = password;
    if (const auto at = host.rfind('@'); at != std::string::npos) {
        if (user.empty()) connection.user = DavListing::unescaped(host.substr(0, at));
        host.erase(0, at + 1);
    }
    std::transform(host.begin(), host.end(), host.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (host.empty() || host.find_first_of(" ,?#") != std::string::npos) return {false, "This is not the address of a server."};

    connection.base = (scheme == "davs" ? "https://" : "http://") + host;
    connection.prefix = kFolder + host;
    connection.server.uri = uri;
    connection.server.name = host.substr(0, host.find(':'));
    connection.server.path = PathBar::normalize(connection.prefix + (slash == std::string::npos ? "" : DavListing::unescaped(uri.substr(slash))));
    if (!isInside(connection.server.path, connection.prefix)) return {false, "This is not the address of a folder."};

    HttpRequest request = question(connection, connection.server.path + "/", "0");
    request.freshLogin = true;
    request.cancelled = cancelled;
    const HttpResponse response = send(request);
    if (response.status == 404) return {false, "This folder is not on the server."};
    if (response.failure == HttpFailure::None && response.status != 401 && response.status != 403
        && (response.status != 207 || DavListing::parse(response.body).empty()))
        return {false, "The server does not offer WebDAV at this address."};
    if (response.status != 207) return outcomeOf(response, connection.server.name);

    std::lock_guard guard(lock);
    std::erase_if(connections, [&](const Connection& other) { return other.server.path == connection.server.path; });
    connections.push_back(std::move(connection));
    return {};
}

Outcome disconnect(const std::string& uri)
{
    std::lock_guard guard(lock);
    std::erase_if(connections, [&](const Connection& connection) { return connection.server.uri == uri; });
    listings.clear();
    return {};
}

std::vector<Server> servers()
{
    std::lock_guard guard(lock);
    std::vector<Server> all;
    for (const Connection& connection : connections) all.push_back(connection.server);
    return all;
}

bool isRemote(const std::string& path)
{
    Connection connection;
    return find(path, connection);
}

bool isRoot(const std::string& path)
{
    Connection connection;
    return find(path, connection) && connection.server.path == path;
}

bool sameServer(const std::string& a, const std::string& b)
{
    Connection first, second;
    return find(a, first) && find(b, second) && first.server.path == second.server.path;
}

std::string serverName(const std::string& path)
{
    Connection connection;
    return find(path, connection) ? connection.server.name : std::string();
}

std::string onlyServer()
{
    const std::vector<Server> all = servers();
    return all.size() == 1 ? all.front().path : std::string();
}

bool canUpload(const std::vector<std::string>& paths)
{
    return !paths.empty() && !servers().empty() && std::none_of(paths.begin(), paths.end(), isRemote);
}

std::string address(const std::string& path)
{
    Connection connection;
    return find(path, connection) ? connection.base + path.substr(connection.prefix.size()) : std::string();
}

Listing list(const std::string& folder, const Cancelled& cancelled, bool keep)
{
    Connection connection;
    if (!find(folder, connection)) return {notConnected(), {}};
    HttpRequest request = question(connection, folder + "/", "1");
    request.cancelled = cancelled;
    const HttpResponse response = send(request);
    if (response.failure != HttpFailure::None || response.status != 207) {
        Outcome outcome = outcomeOf(response, PathBar::baseName(folder));
        if (outcome.ok) outcome = {false, "The server gave an answer that cannot be read."};
        return {outcome, {}};
    }
    Listing listing {{}, DavListing::entries(response.body, folder)};
    if (!keep) return listing;
    std::lock_guard guard(lock);
    if (listings.size() >= kKeptListings) listings.clear();
    listings[folder] = listing.entries;
    return listing;
}

bool known(const std::string& path, Entry& entry)
{
    std::lock_guard guard(lock);
    const auto listing = listings.find(PathBar::parent(path));
    if (listing == listings.end()) return false;
    for (const Entry& item : listing->second) {
        if (item.path != path) continue;
        entry = item;
        return true;
    }
    return false;
}

Outcome exists(const std::string& path, bool& found)
{
    Connection connection;
    if (!find(path, connection)) return notConnected();
    const HttpResponse response = send(question(connection, path, "0"));
    found = response.status == 207 || (response.status >= 300 && response.status < 400);     // a folder can want a "/" at its end
    return found || response.status == 404 ? Outcome {} : outcomeOf(response, PathBar::baseName(path));
}

Outcome createFolder(const std::string& path)
{
    claim(path);
    return simple("MKCOL", path);
}

Outcome createFile(const std::string& path)
{
    Connection connection;
    if (!find(path, connection)) return notConnected();
    claim(path);
    bool taken = false;
    if (const Outcome outcome = exists(path, taken); !outcome.ok) return outcome;
    if (taken) return {false, "\"" + PathBar::baseName(path) + "\" already exists."};
    HttpRequest request = requestFor(connection, "PUT", path);
    request.headers = {{"If-None-Match", "*"}};
    const HttpResponse response = send(request);
    forgetListing(path);
    return outcomeOf(response, PathBar::baseName(path));
}

Outcome remove(const std::string& path, const Cancelled& cancelled)
{
    if (isRoot(path)) return {false, "The whole server folder can't be deleted from here."};
    const Outcome outcome = simple("DELETE", path, cancelled);
    if (outcome.ok) FolderIcons::forget(path);
    return outcome;
}

Outcome move(const std::string& from, const std::string& to, bool replace, const Cancelled& cancelled)
{
    return relocate("MOVE", from, to, replace, cancelled);
}

Outcome copy(const std::string& from, const std::string& to, bool replace, const Cancelled& cancelled)
{
    return relocate("COPY", from, to, replace, cancelled);
}

Outcome download(const std::string& path, const std::string& file, const Progress& progress, const Cancelled& cancelled)
{
    Connection connection;
    if (!find(path, connection)) return notConnected();
    Entry entry;
    const bool measured = known(path, entry);
    HttpRequest request = requestFor(connection, "GET", path);
    request.downloadFile = file;
    request.silenceMs = kDataMs;
    request.progress = progress;
    request.cancelled = cancelled;
    Outcome outcome = outcomeOf(send(request), PathBar::baseName(path));
    struct stat info {};
    if (outcome.ok && stat(file.c_str(), &info) != 0) outcome = outcomeOf({0, {}, HttpFailure::LocalFile}, PathBar::baseName(path));
    if (outcome.ok && measured && static_cast<std::uint64_t>(info.st_size) != entry.size)
        outcome = {false, "\"" + PathBar::baseName(path) + "\" did not arrive in full."};
    if (outcome.ok && measured) setModified(file, entry.modified);
    if (!outcome.ok) unlink(file.c_str());
    return outcome;
}

Outcome readPart(const std::string& path, std::uint64_t offset, std::uint64_t length, std::string& data, const Cancelled& cancelled)
{
    Connection connection;
    if (!find(path, connection)) return notConnected();
    HttpRequest request = requestFor(connection, "GET", path);
    request.headers = {{"Range", "bytes=" + std::to_string(offset) + "-" + std::to_string(offset + length - 1)}, {"Accept-Encoding", "identity"}};
    request.bodyLimit = static_cast<std::size_t>(length);
    request.cancelled = cancelled;
    HttpResponse response = send(request);
    if (const Outcome outcome = outcomeOf(response, PathBar::baseName(path)); !outcome.ok) return outcome;
    if (response.status != 206 || response.body.size() != length) return {false, "The server can't send a part of \"" + PathBar::baseName(path) + "\"."};
    data = std::move(response.body);
    return {};
}

Outcome upload(const std::string& file, const std::string& path, bool replace, const Progress& progress, const Cancelled& cancelled)
{
    Connection connection;
    if (!find(path, connection)) return notConnected();
    // what is replaced stays until the new file is there in full
    const std::string target = replace ? PathBar::parent(path) + "/." + PathBar::baseName(path) + ".part-" + std::to_string(getpid()) : path;
    claim(path);
    claim(target);
    HttpRequest request = requestFor(connection, "PUT", target);
    if (!replace) request.headers = {{"If-None-Match", "*"}};
    request.uploadFile = file;
    request.silenceMs = kDataMs;
    request.progress = progress;
    request.cancelled = cancelled;
    const HttpResponse response = send(request);
    forgetListing(path);
    Outcome outcome = outcomeOf(response, PathBar::baseName(path));
    if (outcome.ok && replace) outcome = move(target, path, true, cancelled);
    // a broken-off upload can leave a part of the file, but one that found another file there must not touch it
    if (!outcome.ok && response.status != 412 && response.failure != HttpFailure::LocalFile) {
        simple("DELETE", target);
        struct stat info {};
        if (response.failure == HttpFailure::Cancelled && stat(file.c_str(), &info) == 0 && info.st_size > 0)
            removeLeftoverLater(target, static_cast<std::uint64_t>(info.st_size));
    }
    return outcome;
}

std::string copiesFolder()
{
    const char* cache = std::getenv("XDG_CACHE_HOME");
    return (cache && *cache ? std::string(cache) : PathBar::homeDirectory() + "/.cache") + "/remote";
}

bool isAtHand(const std::string& path, std::string& file)
{
    file = path;
    if (!isRemote(path)) return true;
    file = copiesFolder() + "/" + std::to_string(std::hash<std::string> {}(path)) + "/" + PathBar::baseName(path);
    Entry entry;
    struct stat info {};
    return known(path, entry) && stat(file.c_str(), &info) == 0 && static_cast<std::uint64_t>(info.st_size) == entry.size
        && entry.modified > 0 && info.st_mtime == entry.modified;
}

Outcome localCopy(const std::string& path, std::string& file, const std::function<void(double)>& progress, const Cancelled& cancelled)
{
    if (isAtHand(path, file)) return {};

    Entry entry;
    known(path, entry);
    const std::string folder = PathBar::parent(file);
    if (progress) progress(0);
    std::error_code error;
    std::filesystem::create_directories(folder, error);
    static std::atomic<unsigned> count {0};
    const std::string part = folder + "/.part-" + std::to_string(++count);      // the same file can be wanted twice at once
    const Outcome outcome = download(path, part, [&](std::uint64_t done) {
        if (progress && entry.size > 0) progress(static_cast<double>(done) / static_cast<double>(entry.size));
    }, cancelled);
    if (!outcome.ok) return outcome;
    if (::rename(part.c_str(), file.c_str()) != 0) return outcomeOf({0, {}, HttpFailure::LocalFile}, PathBar::baseName(path));
    return {};
}

void clearCopies()
{
    std::error_code error;
    std::filesystem::remove_all(copiesFolder(), error);
}

} // namespace WebDav
