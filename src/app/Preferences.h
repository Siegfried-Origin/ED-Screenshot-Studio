#pragma once

#include <filesystem>


// Directory of the files kept between two runs (window layout, presets,
// caches...), created if needed: %APPDATA%\ED Screenshot Studio on Windows. The
// directory of the application is read only once installed. Empty if there is
// none.
std::filesystem::path preferencesDirectory();
