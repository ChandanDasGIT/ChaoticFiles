#include "network/networkshares.h"

#include "process/process.h"
#include "webdav/webdav.h"

#include <algorithm>
#include <cstdlib>
#include <map>
#include <sstream>
#include <unistd.h>

namespace {

std::map<std::string, std::string> fieldsOf(const std::string& text)
{
    std::map<std::string, std::string> fields;
    std::istringstream parts(text);
    std::string part;
    while (std::getline(parts, part, ',')) {
        const auto equals = part.find('=');
        if (equals != std::string::npos) fields[part.substr(0, equals)] = part.substr(equals + 1);
    }
    return fields;
}

bool isScheme(const std::string& uri, const std::string& scheme)
{
    return uri.rfind(scheme + "://", 0) == 0;
}

bool hasUser(const std::string& uri)
{
    const auto start = uri.find("://") + 3;
    return uri.substr(start, uri.find('/', start) - start).find('@') != std::string::npos;
}

// gvfs escapes the path of a mount name like an address, but its slashes too and its spaces not
std::string addressPath(const std::string& escaped)
{
    std::string path;
    for (std::size_t i = 0; i < escaped.size(); ++i) {
        if (escaped.compare(i, 3, "%2F") == 0 || escaped.compare(i, 3, "%2f") == 0) {
            path += '/';
            i += 2;
        } else if (escaped[i] == ' ') {
            path += "%20";
        } else {
            path += escaped[i];
        }
    }
    if (path.empty() || path.back() != '/') path += '/';
    return path;
}

std::string unescaped(const std::string& text)
{
    std::string plain;
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '%' && i + 2 < text.size() && std::isxdigit(static_cast<unsigned char>(text[i + 1]))
            && std::isxdigit(static_cast<unsigned char>(text[i + 2]))) {
            plain += static_cast<char>(std::stoi(text.substr(i + 1, 2), nullptr, 16));
            i += 2;
        } else {
            plain += text[i];
        }
    }
    return plain;
}

std::string lastLine(std::string text)
{
    while (!text.empty() && (text.back() == '\n' || text.back() == ' ')) text.pop_back();
    const auto newline = text.rfind('\n');
    return newline == std::string::npos ? text : text.substr(newline + 1);
}

} // namespace

namespace NetworkShares {

std::string mountsFolder()
{
    const char* runtime = std::getenv("XDG_RUNTIME_DIR");
    return (runtime && *runtime ? std::string(runtime) : "/run/user/" + std::to_string(getuid())) + "/gvfs";
}

bool isOnServer(const std::string& path)
{
    return path.starts_with(mountsFolder() + "/");
}

NetworkShare parseMountName(const std::string& folderName)
{
    NetworkShare share;
    const auto colon = folderName.find(':');
    if (colon == std::string::npos) return share;
    const std::string scheme = folderName.substr(0, colon);
    auto fields = fieldsOf(folderName.substr(colon + 1));

    if (scheme == "smb-share") {
        share.name = fields["share"] + " on " + fields["server"];
        share.uri = "smb://" + fields["server"] + "/" + fields["share"];
    } else if (scheme == "sftp" || scheme == "ftp" || scheme == "dav") {
        share.name = fields["host"];
        const bool secure = scheme == "dav" && fields["ssl"] == "true";
        share.uri = (secure ? "davs" : scheme) + "://" + (fields.count("user") ? fields["user"] + "@" : "") + fields["host"]
                  + (fields.count("port") ? ":" + fields["port"] : "") + addressPath(fields["prefix"]);
    } else {
        return share;
    }
    share.path = mountsFolder() + "/" + folderName;
    return share;
}

// gvfs names a folder after the address: "type:" and its fields in the order of the alphabet, the path last.
std::string folderNameOf(const std::string& uri)
{
    const auto colon = uri.find("://");
    if (colon == std::string::npos) return {};
    std::string scheme = uri.substr(0, colon);
    const auto slash = uri.find('/', colon + 3);
    std::string host = uri.substr(colon + 3, slash == std::string::npos ? slash : slash - colon - 3);
    std::string path = slash == std::string::npos ? std::string() : uri.substr(slash);
    while (!path.empty() && path.back() == '/') path.pop_back();

    std::map<std::string, std::string> fields;
    if (const auto at = host.rfind('@'); at != std::string::npos) {
        std::string user = host.substr(0, at);
        if (const auto domain = user.find(';'); domain != std::string::npos) {
            fields["domain"] = unescaped(user.substr(0, domain));
            user.erase(0, domain + 1);
        }
        fields["user"] = unescaped(user);
        host.erase(0, at + 1);
    }
    if (const auto port = host.rfind(':'); port != std::string::npos && host.find(']', port) == std::string::npos) {
        fields["port"] = host.substr(port + 1);
        host.erase(port);
    }
    if (host.empty()) return {};

    if (scheme == "smb") {
        if (path.empty()) return {};                                         // the server, not one of its shares
        scheme = "smb-share";
        fields["server"] = host;
        fields["share"] = unescaped(path.substr(1, path.find('/', 1) - 1));
        path.clear();
    } else if (scheme == "dav" || scheme == "davs") {
        fields["ssl"] = scheme == "davs" ? "true" : "false";
        scheme = "dav";
        fields["host"] = host;
    } else if (scheme == "sftp" || scheme == "ftp") {
        fields["host"] = host;
    } else {
        return {};
    }

    std::string name;
    for (const auto& [key, value] : fields) name += (name.empty() ? "" : ",") + key + "=" + value;
    if (!path.empty()) {
        name += ",prefix=";
        for (const char c : unescaped(path)) name += c == '/' ? std::string("%2F") : std::string(1, c);
    }
    return scheme + ":" + name;
}

std::string gioList(const std::function<bool()>& cancelled)
{
#ifdef __ANDROID__
    return {};
#endif
    if (Process::findProgram("gio").empty()) return {};
    return Process::run({"gio", "mount", "-li"}, cancelled).output;
}

// "Mount(2): nas -> davs://nas/dav"
std::vector<std::string> mountedUris(const std::string& gioList)
{
    std::vector<std::string> uris;
    std::istringstream lines(gioList);
    for (std::string line; std::getline(lines, line);) {
        const auto start = line.find_first_not_of(' ');
        const auto arrow = line.rfind(" -> ");
        if (start == std::string::npos || line.compare(start, 6, "Mount(") != 0 || arrow == std::string::npos) continue;
        const std::string uri = line.substr(arrow + 4);
        if (std::find(uris.begin(), uris.end(), uri) == uris.end()) uris.push_back(uri);
    }
    return uris;
}

std::vector<NetworkShare> list(const std::string& gioList)
{
    std::vector<NetworkShare> shares;
#ifdef __ANDROID__
    for (const WebDav::Server& server : WebDav::servers()) shares.push_back({server.name, server.path, server.uri});
#endif
    for (const std::string& uri : mountedUris(gioList)) {
        NetworkShare share = parseMountName(folderNameOf(uri));
        if (!share.uri.empty()) shares.push_back(std::move(share));
    }
    return shares;
}

std::string exampleAddress()
{
#ifdef __ANDROID__
    return "https://server/folder";
#else
    return "smb://nas/share or sftp://user@server";
#endif
}

std::string normalizeAddress(const std::string& address)
{
    std::string text = address;
    while (!text.empty() && text.front() == ' ') text.erase(text.begin());
    while (!text.empty() && text.back() == ' ') text.pop_back();
    if (text.rfind("\\\\", 0) == 0) {                   // the Windows way of writing it
        text = text.substr(2);
        for (char& c : text) if (c == '\\') c = '/';
    }
    // gio "connects" to a web address without asking the server, so these mean WebDAV
    if (isScheme(text, "https")) return "davs" + text.substr(5);
    if (isScheme(text, "http")) return "dav" + text.substr(4);
#ifdef __ANDROID__
    const std::string usual = "davs://";
#else
    const std::string usual = "smb://";
#endif
    return text.find("://") == std::string::npos ? usual + text : text;
}

std::string loginAnswers(const std::string& uri, const std::string& user, const std::string& password)
{
    if (isScheme(uri, "smb")) return user + "\n\n" + password + "\n";      // user, domain, password
    const bool asksUser = isScheme(uri, "dav") || isScheme(uri, "davs") || isScheme(uri, "ftp");
    if (asksUser && !hasUser(uri)) return user + "\n" + password + "\n";
    return password + "\n";
}

Outcome connect(const std::string& uri, const std::string& user, const std::string& password,
                const std::function<bool()>& cancelled)
{
#ifdef __ANDROID__
    return WebDav::connect(uri, user, password, cancelled);
#endif
    if (Process::findProgram("gio").empty()) return {false, "gio is not installed, so network folders can't be opened."};

    std::vector<std::string> command {"gio", "mount"};
    std::string answers;
    if (user.empty() && password.empty()) {
        command.push_back("-a");                        // anonymous
    } else {
        answers = loginAnswers(uri, user, password);
    }
    command.push_back(uri);

    const auto result = Process::run(command, cancelled, answers);
    if (result.cancelled) return {false, "Cancelled."};
    if (result.exitCode != 0 && result.errors.find("already mounted") == std::string::npos)
        return {false, lastLine(result.errors)};
    return {};
}

Outcome disconnect(const std::string& uri)
{
#ifdef __ANDROID__
    return WebDav::disconnect(uri);
#endif
    const auto result = Process::run({"gio", "mount", "-u", uri});
    if (result.exitCode != 0) return {false, lastLine(result.errors)};
    return {};
}

} // namespace NetworkShares
