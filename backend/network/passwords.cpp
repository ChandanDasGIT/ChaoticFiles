#include "network/passwords.h"

#include "process/process.h"

#include <vector>

namespace {

Passwords::Store own;

std::vector<std::string> keyringCommand(const std::string& action, const std::string& address, const std::string& label = {})
{
    std::vector<std::string> command {"secret-tool", action};
    if (action == "store") command.push_back("--label=ChaoticFiles: " + label);
    command.insert(command.end(), {"application", "ChaoticFiles", "server", address});
    return command;
}

bool hasKeyring() { return !Process::findProgram("secret-tool").empty(); }

} // namespace

namespace Passwords {

void setStore(Store store) { own = std::move(store); }

Outcome save(const std::string& address, const std::string& label, const std::string& password)
{
    if (password.empty()) {
        clear(address);                              // one from before
        return {};
    }
    if (own.save) return own.save(address, password) ? Outcome {} : Outcome {false, "The password could not be saved safely on this device."};
    if (!hasKeyring()) return {false, "secret-tool is not installed, so the password cannot be saved."};
    const auto result = Process::run(keyringCommand("store", address, label), {}, password);
    if (result.exitCode != 0) return {false, "The keyring did not save the password. " + result.errors};
    return {};
}

std::string load(const std::string& address, const std::function<bool()>& cancelled)
{
    if (own.load) return own.load(address);
    return hasKeyring() ? Process::run(keyringCommand("lookup", address), cancelled).output : std::string();
}

bool clear(const std::string& address)
{
    if (own.clear) own.clear(address);
    else if (hasKeyring()) Process::run(keyringCommand("clear", address));
    return load(address).empty();
}

} // namespace Passwords
