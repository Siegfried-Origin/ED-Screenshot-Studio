#include <app/WindowPlacement.h>
#include <app/Preferences.h>

#include <io/TextFile.h>

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstdio>
#include <exception>


namespace {

constexpr int MinWidth  = 640;
constexpr int MinHeight = 480;

// Part of the display which the window takes the first time.
constexpr float DefaultSize = 0.8f;


std::filesystem::path placementPath()
{
    return preferencesDirectory() / "window.txt";
}

} // namespace


WindowPlacement WindowPlacement::load()
{
    SDL_Rect display = { 0, 0, 1600, 900 };
    SDL_GetDisplayUsableBounds(SDL_GetPrimaryDisplay(), &display);

    WindowPlacement placement;
    placement.width  = (int)(DefaultSize * (float)display.w);
    placement.height = (int)(DefaultSize * (float)display.h);

    try {
        int maximized = 0;

        if (std::sscanf(io::readTextFile(placementPath()).c_str(), "%d %d %d", &placement.width, &placement.height, &maximized) == 3) {
            placement.maximized = maximized != 0;
        }
    }
    catch (const std::exception&) {
        // First run
    }

    // The display may have changed since the last run.
    placement.width  = std::max(std::min(placement.width,  display.w), MinWidth);
    placement.height = std::max(std::min(placement.height, display.h), MinHeight);

    return placement;
}


void WindowPlacement::save() const
{
    try {
        io::writeTextFile(
            placementPath(),
            std::to_string(width) + " " + std::to_string(height) + " " + (maximized ? "1" : "0") + "\n"
        );
    }
    catch (const std::exception& e) {
        SDL_Log("%s", e.what());
    }
}
