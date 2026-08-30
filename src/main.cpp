#include <iostream>
#include <exception>

#ifdef WIN32
#include <windows.h>
#endif

#include <app/GUI.h>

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
    GUI gui;

    try {
        gui.run();
    } catch (const std::exception& e) {
        std::cerr << "Exception: " << e.what() << std::endl;
        return 1;
    }

    return 0;
}