#include <app/UpdateChecker.h>

#include <io/Http.h>

#include <config.h>

#include <imgui.h>
#include <imgui_internal.h>
#include <SDL3/SDL.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>
#include <ctime>
#include <exception>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <thread>
#include <utility>


namespace {

#define REPOSITORY "Siegfried-Origin/ED-Screenshot-Studio"

// Last release which is neither a draft nor a pre-release. The answer is "not
// found" without any release, or when the repository is private.
constexpr const char* LATEST_RELEASE_URL = "https://api.github.com/repos/" REPOSITORY "/releases/latest";
constexpr const char* DOWNLOAD_PAGE = "https://github.com/" REPOSITORY "/releases/latest";

// Between two automatic checks, in seconds
constexpr int64_t CHECK_INTERVAL = 24 * 60 * 60;


// 1.2.3, or 1.2.3-beta which comes before it
struct Version
{
    std::array<int, 3> numbers = {};
    bool preRelease = false;

    bool operator<(const Version& other) const
    {
        return (numbers != other.numbers) ? numbers < other.numbers : preRelease && !other.preRelease;
    }
};


std::optional<Version> parseVersion(const std::string& text)
{
    Version version;

    if (std::sscanf(text.c_str(), "%5d.%5d.%5d", &version.numbers[0], &version.numbers[1], &version.numbers[2]) < 2) {
        return std::nullopt;
    }

    version.preRelease = text.find('-') != std::string::npos;

    return version;
}


// The version is 0.0.0 when it is built without any git tag.
bool isDevelopmentVersion()
{
    const std::optional<Version> version = parseVersion(APP_VERSION_STR);

    return !version || version->numbers == Version().numbers;
}


// Version of a release described in JSON by GitHub, from its tag: v1.2.3. The
// quotes are escaped in the texts of the release, this name is only found where
// it is a key.
std::string releaseVersion(const std::string& json)
{
    const std::string key = "\"tag_name\"";
    const size_t keyPosition = json.find(key);

    if (keyPosition != std::string::npos) {
        const size_t begin = json.find('"', keyPosition + key.size());
        const size_t end = (begin != std::string::npos) ? json.find('"', begin + 1) : begin;

        if (end != std::string::npos) {
            std::string version = json.substr(begin + 1, end - begin - 1);

            if (!version.empty() && version.front() == 'v') {
                version.erase(0, 1);
            }

            const bool valid = version.size() < 32 && std::all_of(version.begin(), version.end(), [](unsigned char c) {
                return std::isalnum(c) || c == '.' || c == '-';
            });

            if (valid && parseVersion(version)) {
                return version;
            }
        }
    }

    throw std::runtime_error("The latest release has no valid version");
}

} // namespace


struct UpdateChecker::Request
{
    std::mutex mutex;
    bool abandoned = false;
    Status status = Status::Checking;
    std::string version;
};


UpdateChecker::UpdateChecker(std::function<void()> wakeUp)
    : _wakeUp(std::move(wakeUp))
{
}


UpdateChecker::~UpdateChecker()
{
    cancel();
}


void UpdateChecker::cancel()
{
    if (_request) {
        std::scoped_lock lock(_request->mutex);
        _request->abandoned = true;
    }

    _request.reset();
    _status = Status::Idle;
}


void UpdateChecker::registerSettingsHandler()
{
    ImGuiSettingsHandler handler;
    handler.TypeName = "Updates";
    handler.TypeHash = ImHashStr("Updates");
    handler.UserData = this;

    handler.ReadOpenFn = [](ImGuiContext*, ImGuiSettingsHandler* handler, const char*) {
        return handler->UserData;
    };

    handler.ReadLineFn = [](ImGuiContext*, ImGuiSettingsHandler*, void* entry, const char* line) {
        UpdateChecker* checker = static_cast<UpdateChecker*>(entry);
        int automatic = 0;
        long long lastCheck = 0;
        char version[32] = "";

        if (std::sscanf(line, "Automatic=%d", &automatic) == 1) {
            checker->_automatic = automatic != 0;
        }
        else if (std::sscanf(line, "LastCheck=%lld", &lastCheck) == 1) {
            checker->_lastCheck = lastCheck;
        }
        else if (std::sscanf(line, "Latest=%31s", version) == 1) {
            checker->_latestVersion = version;
        }
        else if (std::sscanf(line, "Ignored=%31s", version) == 1) {
            checker->_ignoredVersion = version;
        }
    };

    handler.WriteAllFn = [](ImGuiContext*, ImGuiSettingsHandler* handler, ImGuiTextBuffer* buffer) {
        const UpdateChecker* checker = static_cast<const UpdateChecker*>(handler->UserData);

        buffer->appendf("[%s][Main]\n", handler->TypeName);
        buffer->appendf("Automatic=%d\n", checker->_automatic ? 1 : 0);
        buffer->appendf("LastCheck=%lld\n", (long long)checker->_lastCheck);
        buffer->appendf("Latest=%s\n", checker->_latestVersion.c_str());
        buffer->appendf("Ignored=%s\n\n", checker->_ignoredVersion.c_str());
    };

    ImGui::AddSettingsHandler(&handler);
}


void UpdateChecker::update()
{
    if (_request) {
        std::scoped_lock lock(_request->mutex);

        if (_request->status != Status::Checking) {
            _status = _request->status;

            // The last known version is kept after a failure.
            if (_status != Status::Failed) {
                _latestVersion = _request->version;
                _lastCheck = std::time(nullptr);
                ImGui::MarkIniSettingsDirty();
            }
        }
    }

    if (_status != Status::Checking) {
        _request.reset();
    }

    const int64_t now = std::time(nullptr);

    // The last check is in the future when the clock was put back.
    const bool isTime = now < _lastCheck || now - std::max(_lastCheck, _lastAttempt) >= CHECK_INTERVAL;

    if (_automatic && isTime && !isDevelopmentVersion()) {
        check();
    }
}


void UpdateChecker::check()
{
    if (_status == Status::Checking) {
        return;
    }

    _status = Status::Checking;
    _lastAttempt = std::time(nullptr);
    _request = std::make_shared<Request>();

    std::thread([request = _request, wakeUp = _wakeUp]() {
        Status status = Status::Failed;
        std::string version;

        try {
            const io::HttpResponse response = io::httpGet(LATEST_RELEASE_URL, "ED-Screenshot-Studio/" APP_VERSION_STR);

            if (response.status == 200) {
                version = releaseVersion(response.body);
                status = Status::Done;
            }
            else if (response.status == 404) {
                status = Status::NoRelease;
            }
            else {
                SDL_Log("Failed to look for updates: status %d", response.status);
            }
        }
        catch (const std::exception& e) {
            SDL_Log("Failed to look for updates: %s", e.what());
        }

        std::scoped_lock lock(request->mutex);

        if (!request->abandoned) {
            request->status = status;
            request->version = version;
            wakeUp();
        }
    }).detach();
}


bool UpdateChecker::isUpdateAvailable() const
{
    const std::optional<Version> current = parseVersion(APP_VERSION_STR);
    const std::optional<Version> latest = parseVersion(_latestVersion);

    return current && latest && *current < *latest;
}


void UpdateChecker::ignoreLatestVersion()
{
    _ignoredVersion = _latestVersion;
    ImGui::MarkIniSettingsDirty();
}


void UpdateChecker::setAutomatic(bool automatic)
{
    _automatic = automatic;
    ImGui::MarkIniSettingsDirty();
}


const char* UpdateChecker::downloadPage()
{
    return DOWNLOAD_PAGE;
}
