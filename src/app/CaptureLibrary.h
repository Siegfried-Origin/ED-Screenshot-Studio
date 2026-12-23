#pragma once

#include <io/GameJournal.h>

#include <SDL3/SDL.h>

#include <ctime>
#include <filesystem>
#include <functional>
#include <future>
#include <string>
#include <vector>


// Image of the library
struct Capture
{
    std::filesystem::path filepath;

    // Name of the file (UTF-8)
    std::string name;

    // When the capture was taken: from its name, or the date of the file. It is
    // the hour of the name, read in the time zone of this computer: made to be
    // shown, the journal is searched with the exact time.
    std::time_t time = 0;

    SDL_Time modifyTime = 0;

    // Where it was taken, from the journal of the game.
    io::GameLocation location;

    // Stars, in [0, MaxRating]
    int rating = 0;

    bool selected = false;

    static constexpr int MaxRating = 5;
};


// Captures of a folder, in chronological order, with their place in the galaxy
// and their ratings. The ratings are kept in a text file of the folder, so that
// they follow it.
//
// The folder is read in the background, and again when its content changes. All
// the functions must be called from the main thread.
class CaptureLibrary
{
public:
    // wakeUp is called, from another thread, when the folder has been read.
    explicit CaptureLibrary(std::function<void()> wakeUp);

    // True for the images the application can open.
    static bool isSupported(const std::filesystem::path& filepath);

    // Shows another folder, also remembered for the next time.
    void setFolder(const std::filesystem::path& folder);
    const std::filesystem::path& folder() const { return _folder; }

    // Reads the places of the captures in the journal of another folder, also
    // remembered for the next time. An empty path goes back to the folder where
    // the game writes it.
    void setJournalFolder(const std::filesystem::path& folder);

    // Empty when the journal of the game is not found.
    const std::filesystem::path& journalFolder() const { return _journalFolder; }

    // False for a folder chosen by the user.
    bool isJournalFolderAutomatic() const { return _journalFolderAutomatic; }

    // Looks for the changes of the folder. To call at each frame.
    void update();

    // True while the folder is being read.
    bool isBusy() const { return _scan.valid(); }

    const std::vector<Capture>& captures() const { return _captures; }

    // Indices of the captures matching the filter.
    const std::vector<size_t>& shown() const { return _shown; }

    // Only shows the captures with at least the given rating, whose name,
    // place and date contain all the words of the text.
    void setFilter(const std::string& text, int minRating);

    // Capture of a file, nullptr when it is not in the library.
    const Capture* find(const std::filesystem::path& filepath) const;

    // To call when the settings of a file change: its thumbnail tells if it has
    // some.
    void fileChanged(const std::filesystem::path& filepath);

    // Capture shown after (offset 1) or before (offset -1) the given one,
    // nullptr when there is none. Without a current capture, the first or the
    // last one.
    const Capture* neighbour(const std::filesystem::path& filepath, int offset) const;

    // Selection, limited to the captures shown.
    void setSelected(size_t index, bool selected) { _captures[index].selected = selected; }
    void clearSelection();
    size_t selectionCount() const;

    // Selected captures, or all the ones shown without a selection.
    std::vector<Capture> selectionOrShown() const;

    // Throws an exception when the ratings cannot be saved. The captures which
    // are not in the library are ignored.
    void setRating(const std::vector<Capture>& captures, int rating);

    // Names of the captures from their date and place, e.g.
    // "2026-12-21 192217 Sol - Earth". The place is left out when unknown.
    static std::string descriptiveName(const Capture& capture);

    // Gives its descriptive name to the file of a capture. Returns the new
    // path. Throws an exception when the file cannot be renamed.
    std::filesystem::path rename(const std::filesystem::path& filepath);

private:
    using Ratings = std::vector<std::pair<std::string, int>>;

    // Reads a folder. known holds the captures already read, whose location
    // does not have to be looked up again.
    static std::vector<Capture> scanFolder(
        const std::filesystem::path& folder,
        const std::filesystem::path& journalFolder,
        const std::vector<Capture>& known
    );

    void startScan();
    void applyFilter();

    static Ratings loadRatings(const std::filesystem::path& folder);
    void saveRatings() const;

    // Date of the last change of the folder: a file added, removed or renamed.
    SDL_Time folderModifyTime() const;

    std::function<void()> _wakeUp;

    std::filesystem::path _journalFolder;
    bool _journalFolderAutomatic = true;

    std::filesystem::path _folder;
    SDL_Time _folderModifyTime = 0;
    Uint64 _nextCheckTime = 0;

    // The folder changed while it was being read.
    bool _scanOutdated = false;

    std::vector<Capture> _captures;
    std::vector<size_t> _shown;

    std::vector<std::string> _filterWords;
    int _filterRating = 0;

    // Last, to wait for the scan before anything else is destroyed.
    std::future<std::vector<Capture>> _scan;

    // File of the ratings, one "rating name" per line.
    static constexpr const char* RatingsFileName = "ED Screenshot Studio ratings.txt";

    // Time between two checks of the folder, in ms.
    static constexpr Uint64 CheckInterval = 2000;
};
