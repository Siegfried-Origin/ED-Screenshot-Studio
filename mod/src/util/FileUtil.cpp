#include "FileUtil.h"

#include <windows.h>
#include <shlobj.h>

#include <ctime>
#include <fstream>


std::filesystem::path FileUtil::getDefaultScreenshotFolder()
{
    PWSTR path = nullptr;
    std::filesystem::path result;

    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Pictures, 0, NULL, &path))) {
        result = path;
    }
    CoTaskMemFree(path);

    return result / L"ED Screenshot";
}


std::filesystem::path FileUtil::reserveScreenshotPath(
    const std::filesystem::path& folder,
    const std::string& extension)
{
    std::error_code ec;
    std::filesystem::create_directories(folder, ec);

    const std::time_t now = std::time(nullptr);
    std::tm tm;
    localtime_s(&tm, &now);

    char prefix[64];
    std::strftime(prefix, sizeof(prefix), "Screenshot-%Y-%m-%d-%H%M%S", &tm);

    std::filesystem::path path = folder / (prefix + extension);

    // Several screenshots in the same second
    for (int i = 2; std::filesystem::exists(path); i++) {
        path = folder / (prefix + ("-" + std::to_string(i)) + extension);
    }

    std::ofstream reserve(path, std::ios::binary);

    return path;
}
