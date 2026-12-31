#pragma once
#include "fileops/fileops.h"

#include <string>
#include <vector>

struct Phone {
    std::string name;            // "POCO X3 Pro"
    std::string uri;             // mtp://Xiaomi_POCO_X3_Pro_6a91fef5/
    std::string path;            // the folder gvfs shows it as; empty while it is not mounted
};

// Phones and cameras plugged in by USB. They are not disks (MTP and PTP), so lsblk does not see them;
// gvfs does, and `gio mount` makes each one appear as a normal folder under the gvfs folder.
namespace Phones {

std::vector<Phone> parseGioList(const std::string& text, const std::string& gvfsFolder);   // `gio mount -li`
std::string folderName(const std::string& uri);              // mtp://abc/ becomes "mtp:host=abc"
std::vector<Phone> list(const std::string& gioList);         // only reads that list: a phone that hangs still shows up
Outcome mount(const std::string& uri, std::string* path);
Outcome unmount(const std::string& uri);
// Whether the server or phone that a folder is on is connected, from `gio mount -li`. The folder is not touched.
bool isConnected(const std::string& path, const std::string& gioList);
// A folder a tab can open. One on a server or phone may not answer, so there only the connection counts.
bool canOpen(const std::string& path);
bool isPhoneUri(const std::string& uri);                     // mtp:// or gphoto2://

} // namespace Phones
