#include "network/savedservers.h"

#include "pathbar/pathbar.h"
#include "process/process.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <future>
#include <unistd.h>

namespace {

struct Address {
    std::string scheme, user, host, path;          // the path without a slash at its end
};

std::string unescaped(const std::string& text)
{
    std::string out;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const bool escape = text[i] == '%' && i + 2 < text.size() && std::isxdigit(static_cast<unsigned char>(text[i + 1]))
                         && std::isxdigit(static_cast<unsigned char>(text[i + 2]));
        if (escape) {
            out += static_cast<char>(std::stoi(text.substr(i + 1, 2), nullptr, 16));
            i += 2;
        } else {
            out += text[i];
        }
    }
    return out;
}

std::string lowered(std::string text)
{
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

Address split(const std::string& uri)
{
    Address parts;
    const auto colon = uri.find("://");
    if (colon == std::string::npos) return parts;
    parts.scheme = lowered(uri.substr(0, colon));
    const auto slash = uri.find('/', colon + 3);
    std::string host = uri.substr(colon + 3, slash == std::string::npos ? slash : slash - colon - 3);
    const auto at = host.rfind('@');
    if (at != std::string::npos) {
        parts.user = unescaped(host.substr(0, at));
        host = host.substr(at + 1);
    }
    parts.host = lowered(host);
    if (slash != std::string::npos) parts.path = unescaped(uri.substr(slash));
    while (!parts.path.empty() && parts.path.back() == '/') parts.path.pop_back();
    return parts;
}

bool write(const std::vector<SavedServer>& servers)
{
    const std::filesystem::path path = SavedServers::filePath();
    std::error_code error;
    std::filesystem::create_directories(path.parent_path(), error);
    const std::string temporary = path.string() + ".tmp-" + std::to_string(getpid());
    {
        std::ofstream file(temporary, std::ios::trunc);
        for (const SavedServer& server : servers) file << server.address << '\t' << server.user << '\n';
        if (!file.flush()) {
            file.close();
            std::filesystem::remove(temporary, error);
            return false;
        }
    }
    std::filesystem::rename(temporary, path, error);
    return !error;
}

std::vector<std::string> keyringCommand(const std::string& action, const std::string& address)
{
    std::vector<std::string> command {"secret-tool", action};
    if (action == "store") command.push_back("--label=ChaoticFiles: " + SavedServers::nameOf(address));
    command.insert(command.end(), {"application", "ChaoticFiles", "server", address});
    return command;
}

std::string pathOf(const std::string& address)
{
    for (const NetworkShare& share : NetworkShares::list())
        if (SavedServers::isOn(address, share)) return share.path;
    return {};
}

} // namespace

namespace SavedServers {

std::string filePath()
{
    const char* config = std::getenv("XDG_CONFIG_HOME");
    return (config && *config ? std::string(config) : PathBar::homeDirectory() + "/.config") + "/ChaoticFiles/saved-servers";
}

std::vector<SavedServer> list()
{
    std::vector<SavedServer> servers;
    std::ifstream file(filePath());
    std::string line;
    while (std::getline(file, line)) {
        const auto tab = line.find('\t');
        if (tab == 0 || tab == std::string::npos) continue;
        servers.push_back({line.substr(0, tab), line.substr(tab + 1)});
    }
    return servers;
}

Outcome remember(const SavedServer& server, const std::string& password)
{
    if ((server.address + server.user).find_first_of("\t\n") != std::string::npos)
        return {false, "The address or the user name has a character that cannot be saved."};
    if (!password.empty()) {
        if (Process::findProgram("secret-tool").empty())
            return {false, "secret-tool is not installed, so the password cannot be saved."};
        const auto result = Process::run(keyringCommand("store", server.address), {}, password);
        if (result.exitCode != 0) return {false, "The keyring did not save the password. " + result.errors};
    } else if (!Process::findProgram("secret-tool").empty()) {
        Process::run(keyringCommand("clear", server.address));          // one from before
    }

    std::vector<SavedServer> servers = list();
    const auto same = std::find_if(servers.begin(), servers.end(), [&](const SavedServer& other) { return other.address == server.address; });
    if (same != servers.end()) *same = server;
    else servers.push_back(server);
    if (!write(servers)) return {false, "The list of servers could not be written."};
    return {};
}

Outcome forget(const std::string& address)
{
    std::vector<SavedServer> servers = list();
    std::erase_if(servers, [&](const SavedServer& server) { return server.address == address; });
    if (!write(servers)) return {false, "The list of servers could not be written."};
    if (Process::findProgram("secret-tool").empty()) return {};
    Process::run(keyringCommand("clear", address));
    if (!Process::run(keyringCommand("lookup", address)).output.empty())
        return {false, "The server is forgotten, but its password is still in the keyring."};
    return {};
}

ServerConnection connect(const std::string& address, const std::string& user, const std::string& password, bool remembered,
                         const std::function<bool()>& cancelled)
{
    const std::string uri = NetworkShares::normalizeAddress(address);
    ServerConnection connection;
    connection.outcome = NetworkShares::connect(uri, user, password, cancelled);
    if (!connection.outcome.ok) return connection;
    connection.path = pathOf(uri);
    if (remembered) connection.notSaved = remember({uri, user}, password).error;
    return connection;
}

ServerConnection connectSaved(const std::string& address, const std::function<bool()>& cancelled)
{
    const std::vector<SavedServer> servers = list();
    const auto server = std::find_if(servers.begin(), servers.end(), [&](const SavedServer& other) { return other.address == address; });
    if (server == servers.end()) return {{false, "This server is no longer remembered."}, {}, {}};
    std::string password;
    if (!Process::findProgram("secret-tool").empty())
        password = Process::run(keyringCommand("lookup", address), cancelled).output;
    return connect(address, server->user, password, false, cancelled);
}

std::string connectAll(const std::function<bool()>& cancelled)
{
    // all at once, so one that does not answer does not hold up the others
    std::vector<std::pair<std::string, std::future<ServerConnection>>> attempts;
    for (const SavedServer& server : list())
        if (pathOf(server.address).empty())
            attempts.emplace_back(nameOf(server.address), std::async(std::launch::async, connectSaved, server.address, cancelled));

    std::vector<std::string> names;
    std::string error;
    for (auto& [name, attempt] : attempts) {
        const ServerConnection connection = attempt.get();
        if (connection.outcome.ok) continue;
        names.push_back(name);
        error = connection.outcome.error;
    }
    if (names.empty()) return {};
    if (names.size() == 1) return names.front() + " was not connected: " + error;
    std::string text = "Not connected: " + names.front();
    for (std::size_t i = 1; i < names.size(); ++i) text += ", " + names[i];
    return text;
}

bool isOn(const std::string& address, const NetworkShare& share)
{
    const Address a = split(address);
    const Address b = split(share.uri);
    if (a.host.empty() || a.scheme != b.scheme || a.host != b.host) return false;
    if (!a.user.empty() && !b.user.empty() && a.user != b.user) return false;
    return a.path == b.path || a.path.rfind(b.path + "/", 0) == 0;
}

std::string nameOf(const std::string& address)
{
    const Address parts = split(address);
    if (parts.scheme == "smb" && parts.path.size() > 1) {
        const std::string share = parts.path.substr(1, parts.path.find('/', 1) - 1);
        return share + " on " + parts.host;
    }
    return parts.host.substr(0, parts.host.find(':'));
}

std::vector<ServerEntry> entries(const std::vector<NetworkShare>& shares, const std::vector<SavedServer>& saved)
{
    std::vector<ServerEntry> all;
    for (const NetworkShare& share : shares) all.push_back({share.name, share.path, share.uri, {}});
    for (const SavedServer& server : saved) {
        std::size_t i = 0;
        while (i < shares.size() && !(all[i].address.empty() && isOn(server.address, shares[i]))) ++i;
        if (i < shares.size()) all[i].address = server.address;
        else all.push_back({nameOf(server.address), {}, {}, server.address});
    }
    return all;
}

} // namespace SavedServers
