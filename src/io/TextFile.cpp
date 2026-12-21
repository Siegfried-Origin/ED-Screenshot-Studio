#include <io/TextFile.h>

#include <fstream>
#include <iterator>
#include <stdexcept>

std::string io::readTextFile(const std::filesystem::path& filepath)
{
    std::ifstream file(filepath, std::ios::binary);

    if (!file) {
        throw std::runtime_error("Failed to open file: " + filepath.u8string());
    }

    return std::string(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
}


void io::writeTextFile(const std::filesystem::path& filepath, const std::string& text)
{
    std::ofstream file(filepath, std::ios::binary);

    file << text;
    file.close();

    if (!file) {
        throw std::runtime_error("Failed to write file: " + filepath.u8string());
    }
}
