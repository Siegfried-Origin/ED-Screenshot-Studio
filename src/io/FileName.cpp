#include <io/FileName.h>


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
