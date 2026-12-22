#pragma once

#include <filesystem>


namespace io
{
    // Lock held by a single process at a time, through a file created for it.
    // The system releases it when the process ends, even after a crash.
    class FileLock
    {
    public:
        // Tries to take the lock, without waiting. See isLocked().
        explicit FileLock(const std::filesystem::path& filepath);
        ~FileLock();

        FileLock(const FileLock&) = delete;
        FileLock& operator=(const FileLock&) = delete;

        // False when another process, or another object, holds the lock.
        bool isLocked() const;

    private:
#ifdef _WIN32
        void* _file = nullptr;
#else
        int _file = -1;
#endif
    };
}
