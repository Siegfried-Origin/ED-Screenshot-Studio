#include <iostream>
#include <exception>

#ifdef WIN32
#include <windows.h>
#endif

#include <app/GUI.h>
#include <config.h>

#ifdef WIN32
int WINAPI wWinMain(
    _In_ HINSTANCE hInstance,
    _In_opt_ HINSTANCE hPrevInstance,
    _In_ LPWSTR lpCmdLine,
    _In_ int nShowCmd)
#else
int main(int argc, char* argv[])
#endif
{
    try {
        GUI gui;
        gui.run();
    } catch (const std::exception& e) {
        // Also shown in a message box: there is no console to read it from
        // in a WIN32 application. SDL allows this call even after SDL_Quit().
        std::cerr << "Exception: " << e.what() << std::endl;
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, APP_NAME_STR, e.what(), nullptr);
        return 1;
    }

    return 0;
}