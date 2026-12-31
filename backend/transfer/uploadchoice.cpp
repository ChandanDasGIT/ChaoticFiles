#include "transfer/uploadchoice.h"

#include "format/format.h"
#include "pathbar/pathbar.h"
#include "webdav/webdav.h"

std::string UploadChoice::chooseFiles(const std::string& destination)
{
    close();
    m_step = Step::Files;
    m_destination = destination;
    return PathBar::homeDirectory();
}

std::string UploadChoice::choosePlace(std::vector<std::string> paths, std::size_t shared)
{
    close();
    m_paths = std::move(paths);
    m_shared = shared;
    const std::string server = WebDav::onlyServer();
    m_step = server.empty() ? Step::Server : Step::Place;
    return server;
}

bool UploadChoice::takeServer()
{
    if (m_step != Step::Server) return false;
    m_step = Step::Place;
    return true;
}

void UploadChoice::close()
{
    *this = {};
}

UploadChoice::Tap UploadChoice::tap(bool isFolder) const
{
    if (isFolder) return Tap::OpenFolder;
    return m_step == Step::Files ? Tap::Tick : Tap::Nothing;
}

bool UploadChoice::backLeaves(bool canGoBack) const
{
    return !browsing() || !canGoBack;
}

bool UploadChoice::ready(bool loading, bool failed, int ticked) const
{
    if (m_step == Step::Files) return ticked > 0;
    return m_step == Step::Place && !loading && !failed;
}

std::string UploadChoice::summary(const std::string& ticked) const
{
    if (m_step == Step::Files) return ticked;
    return open() ? Format::itemCount(m_paths.size() + m_shared) : std::string();
}

std::string UploadChoice::hint() const
{
    switch (m_step) {
    case Step::Files: return "Tick what to upload";
    case Step::Server: return "Choose a server";
    case Step::Place: return "Open the folder to upload to";
    case Step::Closed: break;
    }
    return {};
}

std::string UploadChoice::startText() const
{
    return choosesPlace() ? "Upload Here" : "Upload";
}

std::vector<std::string> UploadChoice::sources(const std::vector<std::string>& ticked) const
{
    return m_step == Step::Files ? ticked : m_paths;
}

std::string UploadChoice::destination(const std::string& shown) const
{
    return m_step == Step::Files ? m_destination : shown;
}
