#include <app/SessionRecovery.h>
#include <app/Preferences.h>

#include <io/FileName.h>
#include <io/TextFile.h>

#include <exception>
#include <utility>


namespace {

// The path of the image is on the first line, followed by its settings.
std::optional<SessionRecovery::Session> readSession(const std::filesystem::path& filepath)
{
    try {
        const std::string text = io::readTextFile(filepath);
        const size_t lineEnd = text.find('\n');

        if (lineEnd != std::string::npos) {
            return SessionRecovery::Session{ std::filesystem::u8path(text.substr(0, lineEnd)), text.substr(lineEnd + 1) };
        }
    }
    catch (const std::exception& e) {
        SDL_Log("Failed to read the interrupted session: %s", e.what());
    }

    return std::nullopt;
}

} // namespace


SessionRecovery::SessionRecovery()
{
    const std::filesystem::path preferences = preferencesDirectory();

    if (preferences.empty()) {
        return;
    }

    const std::filesystem::path directory = preferences / "Recovery";
    std::error_code error;
    std::filesystem::create_directories(directory, error);

    // Takes the file of an interrupted session, otherwise the first free one.
    for (int i = 1; i <= MaxInstances && !_hasFile; ++i) {
        const std::string name = "session-" + std::to_string(i);
        std::unique_ptr<io::FileLock> lock = std::make_unique<io::FileLock>(directory / (name + ".lock"));

        if (!lock->isLocked()) {
            continue;
        }

        const std::filesystem::path filepath = directory / (name + ".txt");
        _hasFile = std::filesystem::exists(filepath, error);

        if (!_lock || _hasFile) {
            _lock = std::move(lock);
            _filepath = filepath;
        }
    }

    if (_hasFile) {
        _interrupted = readSession(_filepath);
    }
}


void SessionRecovery::keep(const std::filesystem::path& filepath, const ImageSettings& settings)
{
    if (!_lock || (filepath == _keptFilepath && settings == _keptSettings)) {
        return;
    }

    const Uint64 now = SDL_GetTicks();

    if (now < _nextWriteTime) {
        return;
    }

    // After a failure too: the next change tries again.
    _nextWriteTime = now + WriteInterval;
    _keptFilepath = filepath;
    _keptSettings = settings;
    _hasFile = true;

    try {
        io::replaceFile(_filepath, [&](const std::filesystem::path& temporaryPath) {
            io::writeTextFile(temporaryPath, filepath.u8string() + "\n" + serializeSettings(settings, SettingsScope::All));
        });
    }
    catch (const std::exception& e) {
        SDL_Log("Failed to keep the unsaved settings: %s", e.what());
    }
}


void SessionRecovery::clear()
{
    if (!_hasFile) {
        return;
    }

    std::error_code error;
    std::filesystem::remove(_filepath, error);

    _hasFile = false;
    _keptFilepath.clear();
    _interrupted.reset();
}
