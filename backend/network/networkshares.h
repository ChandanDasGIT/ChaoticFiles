#pragma once
#include "fileops/fileops.h"

#include <functional>
#include <string>
#include <vector>

struct NetworkShare {
    std::string name;          // "files on nas"
    std::string path;          // the folder it appears as
    std::string uri;           // smb://nas/files
};

// NAS and server folders (SMB, SFTP, FTP, WebDAV), reached through gvfs, which makes each one appear as a normal folder.
// Android has no gvfs: there they are WebDav servers only.
// Passwords go to gio on its standard input, so they never show in a process list, and are not kept.
namespace NetworkShares {

std::string mountsFolder();                                        // where gvfs puts them
NetworkShare parseMountName(const std::string& folderName);        // "smb-share:server=nas,share=files"
bool isOnServer(const std::string& path);                          // or on a phone, which gvfs puts there too
std::string folderNameOf(const std::string& uri);                  // the other way round; empty if it is not a server's folder
// What `gio mount -li` says. The folders themselves are never touched: one that doesn't answer would hang the caller.
std::string gioList(const std::function<bool()>& cancelled = {});
std::vector<std::string> mountedUris(const std::string& gioList);
std::vector<NetworkShare> list(const std::string& gioList);
std::string exampleAddress();                                      // what an empty address field shows
std::string normalizeAddress(const std::string& address);          // "nas/files" becomes "smb://nas/files"
// What gio asks for, in the order it asks: a user name comes first unless the address already has one.
std::string loginAnswers(const std::string& uri, const std::string& user, const std::string& password);
Outcome connect(const std::string& uri, const std::string& user, const std::string& password,
                const std::function<bool()>& cancelled);
Outcome disconnect(const std::string& uri);

} // namespace NetworkShares
