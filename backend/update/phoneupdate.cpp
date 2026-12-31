#include "update/phoneupdate.h"

#include "hashing/hashing.h"
#include "update/update.h"

#include <filesystem>
#include <vector>

namespace fs = std::filesystem;

namespace {

constexpr char kSha256[] = "sha256:";

std::int64_t sizeOf(const std::string& path)
{
    std::error_code problem;
    const auto size = fs::file_size(path, problem);
    return problem ? 0 : static_cast<std::int64_t>(size);
}

} // namespace

bool PhoneUpdate::isPhoneFile(const std::string& fileName)
{
    return fileName.ends_with(".apk") && fileName.find('/') == std::string::npos;
}

void PhoneUpdate::showUnfinished(const std::string& version)
{
    m_release.version = version;
    m_unfinished = true;
}

bool PhoneUpdate::start(const std::string& pending)
{
    if (!Update::isNewer(pending, m_running)) return false;
    showUnfinished(pending);
    return true;
}

bool PhoneUpdate::startCheck(bool byHand)
{
    if (m_check == Check::Checking || busy()) return false;
    m_byHand = byHand;
    if (byHand) m_check = Check::Checking;
    return true;
}

void PhoneUpdate::checkFailed()
{
    if (m_byHand) m_check = Check::Failed;
}

bool PhoneUpdate::found(const Release& release, const std::string& skipped)
{
    if (m_downloading) return false;
    const bool any = m_byHand || m_unfinished;             // also a skipped one, and one with no file for phones
    if (!Update::isNewer(release.version, m_running) || (!any && release.version == skipped)) {
        if (m_byHand) m_check = Check::Latest;
        return false;
    }
    if (release.url.empty() && !any) return false;
    if (release.version != m_release.version) m_unfinished = false;
    m_release = release;
    if (m_byHand) m_check = Check::Found;
    return true;
}

std::string PhoneUpdate::checkText() const
{
    switch (m_check) {
    case Check::Checking: return "Checking for a new version…";
    case Check::Latest: return "This is the newest version.";
    case Check::Failed: return "Couldn't reach GitHub. Check your connection, or look on the releases page.";
    case Check::Found: return "A new version is out.";
    case Check::NotAsked: break;
    }
    return "Look for a new version now.";
}

std::string PhoneUpdate::checkButton() const
{
    return m_check == Check::Checking ? "Checking…" : m_check == Check::Found ? "Show update" : "Check now";
}

std::string PhoneUpdate::title() const
{
    if (m_needsPermission) return "Allow installing";
    if (m_downloading) return "Downloading version " + m_release.version;
    return m_unfinished ? "The update didn't finish" : "Update available";
}

std::string PhoneUpdate::text() const
{
    if (m_downloading) return "";
    if (m_needsPermission)
        return "Android asks you to allow ChaoticFiles under “Install unknown apps”. Turn it on and come back: the update then installs.";
    if (m_unfinished)
        return "Version " + m_release.version + " didn't install: you still have version " + m_running
               + (canInstall() ? ". Try again, or download it yourself from its page." : ". Get it from its download page.");
    return "Version " + m_release.version + " is available. You have version " + m_running
           + (canInstall() ? "." : ". Get it from its download page.");
}

std::string PhoneUpdate::notes() const
{
    return m_downloading || m_needsPermission || m_unfinished ? "" : m_release.notes;
}

std::string PhoneUpdate::mainButton() const
{
    if (m_downloading) return "";
    if (m_needsPermission) return "Open settings";
    if (!canInstall()) return "Download page";
    return !m_error.empty() || m_unfinished ? "Try again" : "Update";
}

PhoneUpdate::Step PhoneUpdate::mainStep() const
{
    if (m_downloading) return Step::Nothing;
    if (m_needsPermission) return Step::OpenPermission;
    return canInstall() ? Step::Download : Step::OpenPage;
}

bool PhoneUpdate::offersPage() const
{
    return (!m_error.empty() || m_unfinished) && canInstall() && !m_downloading && !m_needsPermission;
}

bool PhoneUpdate::offersSkip() const
{
    return m_error.empty() && !m_unfinished && !m_downloading && !m_needsPermission;
}

bool PhoneUpdate::startDownload(const std::string& folder)
{
    if (m_downloading || m_release.url.empty()) return false;
    std::error_code problem;
    if (!folder.empty()) fs::create_directories(folder, problem);
    if (folder.empty() || problem) {
        failed(Problem::Saving);
        return false;
    }
    m_target = folder + "/" + m_release.version + "-" + m_release.fileName;      // the version first: see removeOldFiles
    m_error.clear();
    m_unfinished = false;
    m_percent = 0;
    if (!m_release.digest.starts_with(kSha256)) {
        m_error = "This update can't be checked, so it won't be installed. Get it from the release page instead.";
        return false;
    }
    if (sizeOf(part()) > m_release.size) fs::remove(part(), problem);
    m_downloading = true;
    return true;
}

std::int64_t PhoneUpdate::resumeFrom() const
{
    return sizeOf(part());
}

bool PhoneUpdate::needsDownload() const
{
    return !fs::exists(m_target) && resumeFrom() < m_release.size;
}

bool PhoneUpdate::progress(std::int64_t bytes)
{
    const int percent = m_release.size > 0 ? static_cast<int>(bytes * 100 / m_release.size) : 0;
    if (percent == m_percent) return false;
    m_percent = percent;
    return true;
}

void PhoneUpdate::failed(Problem problem)
{
    m_downloading = false;
    m_handedOver = false;
    switch (problem) {
    case Problem::Saving: m_error = "Couldn't save the download."; break;
    case Problem::Download: m_error = "The download failed. Try again."; break;
    case Problem::Settings: m_error = "Couldn't open the system's settings."; break;
    case Problem::Installer: m_error = "Couldn't open Android's installer."; break;
    }
}

PhoneUpdate::Body PhoneUpdate::bodyOf(int httpStatus, std::int64_t from)
{
    if (httpStatus == 206) return Body::Append;
    if (httpStatus == 200) return from > 0 ? Body::StartOver : Body::Append;
    return Body::Ignore;                                   // an error page
}

void PhoneUpdate::downloaded(const std::string& error)
{
    if (!m_downloading) return;                            // cancelled meanwhile
    m_downloading = false;
    m_error = error;
    if (error.empty()) m_file = m_target;
}

std::string PhoneUpdate::finish(const std::string& target, std::int64_t size, const std::string& digest,
                                const std::function<bool()>& cancelled)
{
    std::error_code problem;
    if (!fs::exists(target)) fs::rename(target + ".part", target, problem);
    if (problem) return "Couldn't save the download.";
    // also a copy from an earlier start: a damaged one must never be installed
    std::string hash;
    if (sizeOf(target) == size)
        for (const HashResult& result : Hashing::hashFile(target, {}, cancelled))
            if (result.name == "SHA-256") hash = result.value;
    if (cancelled && cancelled()) return "";
    if (!hash.empty() && kSha256 + hash == digest) return "";
    fs::remove(target, problem);
    return "The download was damaged. Try again.";
}

PhoneUpdate::Next PhoneUpdate::next(bool onScreen, bool allowed)
{
    if (m_file.empty() || !onScreen) return Next::Wait;    // only the app on screen may open the installer
    m_needsPermission = !allowed;
    return allowed ? Next::Install : Next::Wait;
}

void PhoneUpdate::handedOver()
{
    m_file.clear();
    m_handedOver = true;
    m_left = false;
}

bool PhoneUpdate::screenChanged(bool onScreen)
{
    if (!onScreen) {
        m_left = m_handedOver;
        return false;
    }
    // a finished update replaces the app, so coming back means that it was cancelled or failed
    if (!m_handedOver || !m_left) return false;
    m_handedOver = m_left = false;
    showUnfinished(m_release.version);
    return true;
}

void PhoneUpdate::cancel()
{
    m_downloading = false;
    m_file.clear();
    m_needsPermission = false;
    m_unfinished = false;
    m_error.clear();
}

void PhoneUpdate::removeOldFiles(const std::string& folder, const std::string& running)
{
    std::error_code problem;
    std::vector<fs::path> old;
    for (const auto& entry : fs::directory_iterator(folder, problem)) {
        const std::string name = entry.path().filename().string();
        if (!Update::isNewer(name.substr(0, name.find('-')), running)) old.push_back(entry.path());
    }
    for (const fs::path& path : old) fs::remove(path, problem);
}
