#pragma once
#include <cstdint>
#include <functional>
#include <string>

// The app's update on Android, with no network and no Qt: what the update window says and offers, when Android's
// installer opens, and whether a download may be installed. See PhoneUpdater for how it is used.
class PhoneUpdate {
public:
    struct Release {
        std::string version;
        std::string notes;            // what's new, in Markdown
        std::string fileName;         // the APK; empty if the release has none
        std::string url;
        std::int64_t size = 0;
        std::string digest;           // "sha256:…", as GitHub gives it
    };
    enum class Check { NotAsked, Checking, Latest, Failed, Found };
    enum class Step { Nothing, OpenPermission, Download, OpenPage };
    enum class Next { Wait, Install };
    enum class Problem { Saving, Download, Settings, Installer };
    enum class Body { Append, StartOver, Ignore };

    explicit PhoneUpdate(std::string running) : m_running(std::move(running)) {}

    static bool isPhoneFile(const std::string& fileName);

    // At the app's start. `pending` is the version last given to the installer. True: show the window.
    bool start(const std::string& pending);
    bool checksAtStart(bool switchedOn) const { return switchedOn || m_unfinished; }

    bool startCheck(bool byHand);                          // false: one is running, or the window has something to show
    bool busy() const { return m_downloading || !m_file.empty(); }
    bool found(const Release& release, const std::string& skipped);      // true: show the window
    void checkFailed();
    Check check() const { return m_check; }
    std::string checkText() const;
    std::string checkButton() const;

    // the window
    std::string title() const;
    std::string text() const;
    std::string notes() const;
    std::string error() const { return m_downloading ? "" : m_error; }
    std::string mainButton() const;
    std::string closeButton() const { return m_downloading ? "Cancel" : "Later"; }
    Step mainStep() const;
    bool offersPage() const;                               // "Download it yourself"
    bool offersSkip() const;
    bool downloading() const { return m_downloading; }
    int percent() const { return m_percent; }

    // the download
    const Release& release() const { return m_release; }
    bool startDownload(const std::string& folder);         // false: it can't start, and error() may say why
    std::string target() const { return m_target; }
    std::string part() const { return m_target + ".part"; }
    std::int64_t resumeFrom() const;                       // the size of what is there already
    bool needsDownload() const;
    bool progress(std::int64_t bytes);                     // true: the percentage changed
    void failed(Problem problem);
    static Body bodyOf(int httpStatus, std::int64_t from); // what to do with the bytes of an answer
    static bool partIsUseless(int httpStatus) { return httpStatus == 416; }
    void downloaded(const std::string& error);             // what finish() said
    // Blocking. Puts the finished part in place and checks its size and checksum: "" if it may be installed.
    static std::string finish(const std::string& target, std::int64_t size, const std::string& digest,
                              const std::function<bool()>& cancelled);

    // the installer
    Next next(bool onScreen, bool allowed);
    std::string file() const { return m_file; }
    void handedOver();
    bool screenChanged(bool onScreen);                     // true: back from the installer without the update, show the window
    void cancel();                                         // the window closed; what was downloaded stays

    static void removeOldFiles(const std::string& folder, const std::string& running);

private:
    bool canInstall() const { return m_release.version.empty() || !m_release.url.empty(); }
    void showUnfinished(const std::string& version);

    std::string m_running;
    Release m_release;
    Check m_check = Check::NotAsked;
    bool m_byHand = false;
    bool m_downloading = false;
    bool m_needsPermission = false;
    bool m_unfinished = false;
    bool m_handedOver = false;
    bool m_left = false;
    int m_percent = 0;
    std::string m_target;
    std::string m_file;                                    // downloaded and checked, waiting for the installer
    std::string m_error;
};
