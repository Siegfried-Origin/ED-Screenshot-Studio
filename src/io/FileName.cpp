#include <io/FileName.h>

#include <chrono>
#include <stdexcept>
#include <thread>

#ifdef _WIN32

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#endif


namespace {

// Before the extension: "Capture.tmp.tiff"
constexpr const char* TemporarySuffix = ".tmp";


// Replaces a file by another one. Windows refuses it while a program reads the
// file (a thumbnail, an antivirus...): try again for a short time.
void moveInPlace(const std::filesystem::path& source, const std::filesystem::path& destination)
{
    constexpr int MAX_RETRIES = 20;
    constexpr std::chrono::milliseconds RETRY_DELAY(50);

    std::error_code error;
    std::filesystem::rename(source, destination, error);

    for (int i = 0; error && i < MAX_RETRIES; ++i) {
        std::this_thread::sleep_for(RETRY_DELAY);
        std::filesystem::rename(source, destination, error);
    }

    if (error) {
        throw std::runtime_error("Another program may be using the file: " + destination.u8string());
    }
}


// Gives a file the creation date of another one, if it exists. Not worth a
// failure: the date is only lost.
void copyCreationDate(const std::filesystem::path& source, const std::filesystem::path& destination)
{
#ifdef _WIN32
    WIN32_FILE_ATTRIBUTE_DATA attributes;

    if (!GetFileAttributesExW(source.c_str(), GetFileExInfoStandard, &attributes)) {
        return;
    }

    const HANDLE file = CreateFileW(
        destination.c_str(), FILE_WRITE_ATTRIBUTES,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);

    if (file != INVALID_HANDLE_VALUE) {
        SetFileTime(file, &attributes.ftCreationTime, nullptr, nullptr);
        CloseHandle(file);
    }
#else
    // No creation date to set on the other systems
    (void)source;
    (void)destination;
#endif
}

} // namespace


std::string io::validFileName(std::string name)
{
    const std::string forbidden = "<>:\"/\\|?*";

    for (char& c : name) {
        if ((unsigned char)c < 0x20 || forbidden.find(c) != std::string::npos) {
            c = '_';
        }
    }

    // Nor a space or a dot at the end
    while (!name.empty() && (name.back() == '.' || name.back() == ' ')) {
        name.pop_back();
    }

    return name;
}


std::filesystem::path io::uniquePath(
    const std::filesystem::path& folder,
    const std::string& stem,
    const std::string& extension)
{
    std::filesystem::path filepath = folder / std::filesystem::u8path(stem + extension);

    for (int i = 2; std::filesystem::exists(filepath); ++i) {
        filepath = folder / std::filesystem::u8path(stem + " (" + std::to_string(i) + ")" + extension);
    }

    return filepath;
}


void io::replaceFile(
    const std::filesystem::path& filepath,
    const std::function<void(const std::filesystem::path&)>& write)
{
    std::filesystem::path temporaryPath = filepath;
    temporaryPath.replace_extension();
    temporaryPath += TemporarySuffix;
    temporaryPath += filepath.extension();

    try {
        write(temporaryPath);
        copyCreationDate(filepath, temporaryPath);
        moveInPlace(temporaryPath, filepath);
    }
    catch (...) {
        std::error_code error;
        std::filesystem::remove(temporaryPath, error);
        throw;
    }
}


bool io::isTemporaryFile(const std::filesystem::path& filepath)
{
    return filepath.stem().extension() == TemporarySuffix;
}
