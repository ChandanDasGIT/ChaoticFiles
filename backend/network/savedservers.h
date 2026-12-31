#pragma once
#include "network/networkshares.h"

#include <functional>
#include <string>
#include <vector>

struct SavedServer {
    std::string address;       // as it is given to gio
    std::string user;          // empty if none was typed

    bool operator==(const SavedServer&) const = default;
};

// A server in the sidebar: connected, remembered, or both.
struct ServerEntry {
    std::string name;
    std::string path;          // empty while it is not connected
    std::string uri;           // of the connection, to close it
    std::string address;       // of the remembered server, empty if it is not remembered
};

struct ServerConnection {
    Outcome outcome;
    std::string path;          // the folder it appears as
    std::string notSaved;      // connected, but it could not be remembered: why
};

// Servers to connect to again when the app starts. Their addresses are in a file of this app, their passwords in the
// system's keyring (through secret-tool), never in a file.
namespace SavedServers {

std::string filePath();                                            // ~/.config/ChaoticFiles/saved-servers
std::vector<SavedServer> list();
Outcome remember(const SavedServer& server, const std::string& password);
Outcome forget(const std::string& address);

ServerConnection connect(const std::string& address, const std::string& user, const std::string& password, bool remember,
                         const std::function<bool()>& cancelled);
ServerConnection connectSaved(const std::string& address, const std::function<bool()>& cancelled);
// Connects every remembered server that is not connected. Returns what to tell the user, empty if all went well.
std::string connectAll(const std::function<bool()>& cancelled);

bool isOn(const std::string& address, const NetworkShare& share);  // the address is this share or a folder in it
std::string nameOf(const std::string& address);
std::vector<ServerEntry> entries(const std::vector<NetworkShare>& shares, const std::vector<SavedServer>& saved);

} // namespace SavedServers
