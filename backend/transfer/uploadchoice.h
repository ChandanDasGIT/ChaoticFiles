#pragma once
#include <string>
#include <vector>

// Preparing an upload on the phone: first what goes to the server or, for files that are already chosen, where it goes there.
class UploadChoice {
public:
    enum class Tap { OpenFolder, Tick, Nothing };

    // These begin, and return the folder to show. It is empty if a server has to be chosen first.
    std::string chooseFiles(const std::string& destination);
    std::string choosePlace(std::vector<std::string> paths, std::size_t shared);     // `shared`: how many more another app gave
    bool takeServer();                                       // false if none is waited for
    void close();

    bool open() const { return m_step != Step::Closed; }
    bool choosesPlace() const { return m_step == Step::Server || m_step == Step::Place; }
    bool browsing() const { return m_step == Step::Files || m_step == Step::Place; }

    Tap tap(bool isFolder) const;
    bool backLeaves(bool canGoBack) const;                   // Back ends it, instead of going to the folder before
    bool ready(bool loading, bool failed, int ticked) const;
    std::string summary(const std::string& ticked) const;
    std::string hint() const;
    std::string startText() const;

    // what to send and where, from the folder that is shown and what is ticked in it
    std::vector<std::string> sources(const std::vector<std::string>& ticked) const;
    std::string destination(const std::string& shown) const;

private:
    enum class Step { Closed, Files, Server, Place };

    Step m_step = Step::Closed;
    std::string m_destination;
    std::vector<std::string> m_paths;
    std::size_t m_shared = 0;
};
