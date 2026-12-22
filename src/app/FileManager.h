#pragma once

#include <filesystem>
#include <vector>


// Shows files of the same folder in the file manager of the system, selected in
// their folder. An exception is thrown on failure.
void showInFileManager(const std::vector<std::filesystem::path>& filepaths);
