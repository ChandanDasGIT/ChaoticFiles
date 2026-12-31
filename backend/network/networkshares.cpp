#include "network/networkshares.h"

#include "process/process.h"
#include "webdav/webdav.h"

#include <cstdlib>
#include <dirent.h>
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

std::vector<NetworkShare> list()
{
    std::vector<NetworkShare> shares;
#ifdef __ANDROID__
    for (const WebDav::Server& server : WebDav::servers()) shares.push_back({server.name, server.path, server.uri});
#endif
    DIR* dir = opendir(mountsFolder().c_str());
    if (!dir) return shares;
    while (dirent* item = readdir(dir)) {
        NetworkShare share = parseMountName(item->d_name);
        if (!share.uri.empty()) shares.push_back(std::move(share));
    }
    closedir(dir);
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
