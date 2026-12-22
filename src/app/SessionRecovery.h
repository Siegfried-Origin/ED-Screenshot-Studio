#pragma once

#include <app/ImageSettings.h>
#include <io/FileLock.h>

#include <SDL3/SDL.h>

#include <filesystem>
#include <memory>
#include <optional>
#include <string>


// Keeps the unsaved settings of the opened image in a file of the preferences
// directory, to get them back after a crash. The image itself is not modified.
//
// The file is removed once the settings are saved or given up: one found at
// startup, which no other running instance uses, comes from a session which did
// not end normally.
class SessionRecovery
{
public:
    struct Session
    {
        std::filesystem::path filepath;     // Image
        std::string settings;               // See parseSettings()
    };

    // Looks for an interrupted session. SDL must be initialized.
    SessionRecovery();

    // Session interrupted before this one, if any. Its file is left untouched
    // until keep() or clear() is called.
    const std::optional<Session>& interrupted() const { return _interrupted; }

    // Keeps the unsaved settings of an image. To call at each frame: the file
    // is only written when they change, and not too often.
    void keep(const std::filesystem::path& filepath, const ImageSettings& settings);

    // Nothing to keep: everything is saved, or given up.
    void clear();

private:
    // Each running instance uses its own file, protected by a lock. Without
    // one, nothing is kept.
    std::unique_ptr<io::FileLock> _lock;
    std::filesystem::path _filepath;

    std::optional<Session> _interrupted;

    // Content of the file, when it was written by this session.
    std::filesystem::path _keptFilepath;
    ImageSettings _keptSettings;
    bool _hasFile = false;

    Uint64 _nextWriteTime = 0;

    static constexpr int MaxInstances = 16;

    // Time between two writes, in ms.
    static constexpr Uint64 WriteInterval = 2000;
};
