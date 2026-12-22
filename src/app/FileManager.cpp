#include <app/FileManager.h>

#include <SDL3/SDL.h>

#ifdef WIN32
#include <windows.h>
#include <objbase.h>
#include <shlobj.h>
#endif

#include <stdexcept>
#include <string>


#ifdef WIN32

namespace {

// COM is already initialized by SDL on the main thread: this only counts one
// more user.
struct ComScope
{
    const HRESULT result = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);

    ~ComScope()
    {
        if (SUCCEEDED(result)) {
            CoUninitialize();
        }
    }
};


// Identifiers of files for the shell
struct ItemList
{
    std::vector<PIDLIST_ABSOLUTE> items;

    ~ItemList()
    {
        for (PIDLIST_ABSOLUTE item : items) {
            ILFree(item);
        }
    }

    // Returns false if the file does not exist.
    bool add(const std::filesystem::path& filepath)
    {
        const PIDLIST_ABSOLUTE item = ILCreateFromPathW(filepath.c_str());

        if (item) {
            items.push_back(item);
        }

        return item != nullptr;
    }
};

} // namespace


void showInFileManager(const std::vector<std::filesystem::path>& filepaths)
{
    if (filepaths.empty()) {
        return;
    }

    const ComScope com;
    ItemList folder;
    ItemList files;

    for (const std::filesystem::path& filepath : filepaths) {
        if (!files.add(filepath)) {
            throw std::runtime_error("This file no longer exists: " + filepath.u8string());
        }
    }

    const std::filesystem::path folderPath = filepaths.front().parent_path();

    if (!folder.add(folderPath)) {
        throw std::runtime_error("Failed to open the folder: " + folderPath.u8string());
    }

    // Relative to the folder
    std::vector<PCUITEMID_CHILD> selection;

    for (PIDLIST_ABSOLUTE file : files.items) {
        selection.push_back(ILFindLastID(file));
    }

    if (FAILED(SHOpenFolderAndSelectItems(folder.items.front(), (UINT)selection.size(), selection.data(), 0))) {
        throw std::runtime_error("Failed to open the folder: " + folderPath.u8string());
    }
}

#else

void showInFileManager(const std::vector<std::filesystem::path>& filepaths)
{
    if (filepaths.empty()) {
        return;
    }

    // There is no common way to select the files.
    const std::string folder = filepaths.front().parent_path().u8string();

    if (!SDL_OpenURL(("file://" + folder).c_str())) {
        throw std::runtime_error("Failed to open the folder: " + folder);
    }
}

#endif
