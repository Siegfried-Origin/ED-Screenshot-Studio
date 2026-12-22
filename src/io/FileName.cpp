#include <io/FileName.h>


namespace {

// Before the extension: "Capture.tmp.tiff"
constexpr const char* TemporarySuffix = ".tmp";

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
        std::filesystem::rename(temporaryPath, filepath);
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
