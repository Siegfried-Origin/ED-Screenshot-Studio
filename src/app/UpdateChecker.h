#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>


// Looks for a more recent version of the application in the releases published
// on GitHub, without blocking the interface. Nothing is downloaded: the user is
// sent to the page of the release.
//
// The automatic check runs once a day at most and never reports its failures.
// Its result is kept in the ImGui settings file, to be shown until the
// application is updated.
class UpdateChecker
{
public:
    enum class Status
    {
        Idle,
        Checking,
        Done,           // See isUpdateAvailable()
        NoRelease,      // Nothing is published, or not publicly
        Failed          // No network, or no valid answer
    };

    // wakeUp is called from another thread at the end of a check.
    UpdateChecker(std::function<void()> wakeUp);

    ~UpdateChecker();

    UpdateChecker(const UpdateChecker&) = delete;
    UpdateChecker& operator=(const UpdateChecker&) = delete;

    // To be called once, before the first frame.
    void registerSettingsHandler();

    // To be called at each frame: starts the automatic check when it is time,
    // and gets the result of the check in progress.
    void update();

    // Starts a check now, unless there is already one in progress.
    void check();

    // Forgets the check in progress without waiting for its end: wakeUp is no
    // longer called.
    void cancel();

    Status status() const { return _status; }

    // Result of the last successful check.
    bool isUpdateAvailable() const;
    const std::string& latestVersion() const { return _latestVersion; }

    // True when the user should be told about the latest version.
    bool hasNotification() const { return _automatic && isUpdateAvailable() && _latestVersion != _ignoredVersion; }

    // No longer notifies the latest version, only the next ones.
    void ignoreLatestVersion();

    bool isAutomatic() const { return _automatic; }
    void setAutomatic(bool automatic);

    // Page where the latest version is downloaded
    static const char* downloadPage();

private:
    // Shared with the thread, which may outlive this object.
    struct Request;

    std::function<void()> _wakeUp;
    std::shared_ptr<Request> _request;
    Status _status = Status::Idle;

    // Saved in the settings file. The times are in seconds since 1970.
    bool _automatic = true;
    int64_t _lastCheck = 0;
    std::string _latestVersion;
    std::string _ignoredVersion;

    // Last check started by this run, successful or not
    int64_t _lastAttempt = 0;
};
