#pragma once
#include "fileops/fileops.h"

#include <functional>
#include <string>

// The passwords of remembered servers. They go into the system's keyring (through secret-tool), never in a file.
// A system without one gives its own store at the start.
namespace Passwords {

struct Store {
    std::function<bool(const std::string& address, const std::string& password)> save;
    std::function<std::string(const std::string& address)> load;
    std::function<void(const std::string& address)> clear;
};

void setStore(Store store);

Outcome save(const std::string& address, const std::string& label, const std::string& password);    // an empty one clears it
std::string load(const std::string& address, const std::function<bool()>& cancelled = {});
bool clear(const std::string& address);              // false if it is still there

} // namespace Passwords
