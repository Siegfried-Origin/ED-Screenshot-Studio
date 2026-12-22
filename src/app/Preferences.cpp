#include <app/Preferences.h>

#include <SDL3/SDL.h>

#include <config.h>


std::filesystem::path preferencesDirectory()
{
    std::filesystem::path directory;

    if (char* preferences = SDL_GetPrefPath(nullptr, APP_NAME_STR)) {
        directory = std::filesystem::u8path(preferences);
        SDL_free(preferences);
    }

    return directory;
}
