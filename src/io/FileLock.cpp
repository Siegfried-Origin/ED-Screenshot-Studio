#include <io/FileLock.h>

#ifdef _WIN32

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>


io::FileLock::FileLock(const std::filesystem::path& filepath)
{
    // Not shared: opening the file again fails.
    const HANDLE file = CreateFileW(
        filepath.c_str(),
        GENERIC_WRITE, 0, nullptr,
        OPEN_ALWAYS,
        FILE_ATTRIBUTE_NORMAL | FILE_FLAG_DELETE_ON_CLOSE,
        nullptr
    );

    if (file != INVALID_HANDLE_VALUE) {
        _file = file;
    }
}


io::FileLock::~FileLock()
{
    if (isLocked()) {
        CloseHandle(_file);
    }
}


bool io::FileLock::isLocked() const
{
    return _file != nullptr;
}

#else

#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>


io::FileLock::FileLock(const std::filesystem::path& filepath)
{
    _file = open(filepath.c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0600);

    if (_file >= 0 && flock(_file, LOCK_EX | LOCK_NB) != 0) {
        close(_file);
        _file = -1;
    }
}


io::FileLock::~FileLock()
{
    // The file is left in place: removing it could remove the lock which
    // another process just took.
    if (isLocked()) {
        close(_file);
    }
}


bool io::FileLock::isLocked() const
{
    return _file >= 0;
}

#endif // _WIN32
