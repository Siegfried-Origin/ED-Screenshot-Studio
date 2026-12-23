#include <app/CaptureLibrary.h>
#include <app/Preferences.h>

#include <io/DateTime.h>
#include <io/FileName.h>
#include <io/Image.h>
#include <io/TextFile.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <tuple>
#include <unordered_map>
#include <utility>


namespace {

// The accented letters are left as is: they are more than one byte long.
std::string lowercase(std::string text)
{
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return (char)std::tolower(c); });
    return text;
}


// File which remembers the last folder of the library. Empty without a
// preferences directory.
std::filesystem::path lastFolderFile()
{
    const std::filesystem::path preferences = preferencesDirectory();

    return preferences.empty() ? preferences : preferences / "library.txt";
}


// File which remembers the folder of the journal, when it is chosen by the
// user. Empty without a preferences directory.
std::filesystem::path journalFolderFile()
{
    const std::filesystem::path preferences = preferencesDirectory();

    return preferences.empty() ? preferences : preferences / "journal.txt";
}


// Folder of the journal chosen by the user, empty without any.
std::filesystem::path loadJournalFolder()
{
    try {
        return std::filesystem::u8path(io::readTextFile(journalFolderFile()));
    }
    catch (const std::exception&) {
        return {};
    }
}


SDL_Time modifyTime(const std::filesystem::path& filepath)
{
    SDL_PathInfo info;
    return SDL_GetPathInfo(filepath.u8string().c_str(), &info) ? info.modify_time : 0;
}


bool hasSettings(const std::filesystem::path& filepath)
{
    try {
        return !io::Image::load_settings(filepath).empty();
    }
    catch (const std::exception&) {
        return false;
    }
}


// Exact time of a capture, to search in the journal of the game.
std::time_t exactTime(const Capture& capture, const io::DateTime& nameTime)
{
    SDL_PathInfo info;

    if (!SDL_GetPathInfo(capture.filepath.u8string().c_str(), &info)) {
        return capture.time;
    }

    const std::optional<std::time_t> modified = io::timeFromFile(nameTime, (std::time_t)SDL_NS_TO_SECONDS(info.modify_time));

    // An edited file was changed later: a time zone found from this date would
    // be a coincidence.
    if (modified && (*modified == capture.time || !hasSettings(capture.filepath))) {
        return *modified;
    }

    // Kept when the file is edited, but not when it is copied
    if (info.create_time < info.modify_time) {
        return io::timeFromFile(nameTime, (std::time_t)SDL_NS_TO_SECONDS(info.create_time)).value_or(capture.time);
    }

    return capture.time;
}

} // namespace


CaptureLibrary::CaptureLibrary(std::function<void()> wakeUp)
    : _wakeUp(std::move(wakeUp))
    , _journalFolder(loadJournalFolder())
{
    // The folder chosen by the user is kept even if it is missing: it may be on
    // a drive which is not connected.
    _journalFolderAutomatic = _journalFolder.empty();

    if (_journalFolderAutomatic) {
        _journalFolder = io::GameJournal::defaultDirectory();
    }

    try {
        const std::filesystem::path folder = std::filesystem::u8path(io::readTextFile(lastFolderFile()));

        if (std::filesystem::is_directory(folder)) {
            _folder = folder;
            startScan();
        }
    }
    catch (const std::exception&) {
        // First use: the library shows the folder of the first opened image.
    }
}


bool CaptureLibrary::isSupported(const std::filesystem::path& filepath)
{
    const std::string ext = io::lowercaseExtension(filepath);

    return ext == ".tiff" || ext == ".tif" || ext == ".exr";
}


void CaptureLibrary::setFolder(const std::filesystem::path& folder)
{
    if (folder == _folder) {
        return;
    }

    _folder = folder;
    _captures.clear();
    _shown.clear();
    startScan();

    try {
        io::writeTextFile(lastFolderFile(), _folder.u8string());
    }
    catch (const std::exception& e) {
        // The folder will have to be opened again next time.
        SDL_Log("Failed to remember the folder of the library: %s", e.what());
    }
}


void CaptureLibrary::setJournalFolder(const std::filesystem::path& folder)
{
    _journalFolderAutomatic = folder.empty();
    _journalFolder = _journalFolderAutomatic ? io::GameJournal::defaultDirectory() : folder;

    // The places already known come from the other journal.
    for (Capture& capture : _captures) {
        capture.location = io::GameLocation();
    }

    applyFilter();

    if (!_folder.empty()) {
        startScan();
    }

    try {
        // Empty for the automatic folder
        io::writeTextFile(journalFolderFile(), folder.u8string());
    }
    catch (const std::exception& e) {
        // The folder will have to be chosen again next time.
        SDL_Log("Failed to remember the folder of the journal: %s", e.what());
    }
}


void CaptureLibrary::update()
{
    if (_scan.valid() && _scan.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        std::vector<Capture> captures;

        try {
            captures = _scan.get();
        }
        catch (const std::exception& e) {
            SDL_Log("Failed to read the folder of the library: %s", e.what());
        }

        if (_scanOutdated) {
            startScan();
        }
        else {
            // The ratings and the selection may have changed since the scan
            // started.
            std::unordered_map<std::string, const Capture*> previous;

            for (const Capture& capture : _captures) {
                previous[capture.name] = &capture;
            }

            for (Capture& capture : captures) {
                const auto it = previous.find(capture.name);

                if (it != previous.end()) {
                    capture.rating = it->second->rating;
                    capture.selected = it->second->selected;
                }
            }

            _captures = std::move(captures);
            applyFilter();
        }
    }

    const Uint64 now = SDL_GetTicks();

    if (!_folder.empty() && now >= _nextCheckTime) {
        _nextCheckTime = now + CheckInterval;

        if (folderModifyTime() != _folderModifyTime) {
            startScan();
        }
    }
}


void CaptureLibrary::startScan()
{
    // One at a time: the running one is done again.
    if (_scan.valid() && _scan.wait_for(std::chrono::seconds(0)) != std::future_status::ready) {
        _scanOutdated = true;
        return;
    }

    _scanOutdated = false;
    _folderModifyTime = folderModifyTime();

    _scan = std::async(std::launch::async, [folder = _folder, journalFolder = _journalFolder, known = _captures, wakeUp = _wakeUp]() {
        std::vector<Capture> captures = scanFolder(folder, journalFolder, known);
        wakeUp();

        return captures;
    });
}


std::vector<Capture> CaptureLibrary::scanFolder(
    const std::filesystem::path& folder,
    const std::filesystem::path& journalFolder,
    const std::vector<Capture>& known)
{
    std::unordered_map<std::string, const Capture*> knownCaptures;

    for (const Capture& capture : known) {
        knownCaptures[capture.name] = &capture;
    }

    std::vector<Capture> captures;
    std::error_code error;

    for (std::filesystem::directory_iterator it(folder, error), end; !error && it != end; it.increment(error)) {
        if (!isSupported(it->path()) || io::isTemporaryFile(it->path())) {
            continue;
        }

        Capture capture;
        capture.filepath = it->path();
        capture.name = it->path().filename().u8string();
        capture.modifyTime = modifyTime(it->path());

        const std::optional<io::DateTime> dateTime = io::parseDateTime(capture.name);
        capture.time = dateTime ? io::timeFromLocal(*dateTime) : (std::time_t)SDL_NS_TO_SECONDS(capture.modifyTime);

        captures.push_back(std::move(capture));
    }

    std::sort(captures.begin(), captures.end(), [](const Capture& a, const Capture& b) {
        return std::tie(a.time, a.name) < std::tie(b.time, b.name);
    });

    std::unordered_map<std::string, int> ratings;

    for (const auto& [name, rating] : loadRatings(folder)) {
        ratings[name] = rating;
    }

    // Opened for the first unknown capture only. The game may not be installed
    // on this computer: the captures are only shown without their place.
    std::optional<io::GameJournal> journal;
    bool journalFailed = false;

    for (Capture& capture : captures) {
        const auto rating = ratings.find(capture.name);

        if (rating != ratings.end()) {
            capture.rating = rating->second;
        }

        // The date of the file is the one of its last change, maybe long after
        // the capture was taken.
        const std::optional<io::DateTime> nameTime = io::parseDateTime(capture.name);

        if (!nameTime) {
            continue;
        }

        const auto it = knownCaptures.find(capture.name);

        if (it != knownCaptures.end() && it->second->time == capture.time && !it->second->location.empty()) {
            capture.location = it->second->location;
            continue;
        }

        if (journalFailed) {
            continue;
        }

        try {
            if (!journal) {
                journal.emplace(journalFolder);
            }

            capture.location = journal->locationAt(exactTime(capture, *nameTime));
        }
        catch (const std::exception& e) {
            SDL_Log("Failed to read the journal of the game: %s", e.what());
            journalFailed = true;
        }
    }

    return captures;
}


SDL_Time CaptureLibrary::folderModifyTime() const
{
    return modifyTime(_folder);
}


// ----------------------------------------------------------------------------
// Filter and selection
// ----------------------------------------------------------------------------

void CaptureLibrary::setFilter(const std::string& text, int minRating)
{
    std::istringstream words(lowercase(text));
    std::string word;

    _filterWords.clear();

    while (words >> word) {
        _filterWords.push_back(word);
    }

    _filterRating = minRating;
    applyFilter();
}


void CaptureLibrary::applyFilter()
{
    _shown.clear();

    for (size_t i = 0; i < _captures.size(); ++i) {
        Capture& capture = _captures[i];
        bool matches = capture.rating >= _filterRating;

        if (matches && !_filterWords.empty()) {
            std::string text = capture.name + " " + io::formatLocalTime(capture.time, "%Y-%m-%d");

            for (const std::string& tag : capture.location.tags()) {
                text += " " + tag;
            }

            text = lowercase(text);

            matches = std::all_of(_filterWords.begin(), _filterWords.end(), [&](const std::string& word) {
                return text.find(word) != std::string::npos;
            });
        }

        if (matches) {
            _shown.push_back(i);
        }
        else {
            // Nothing is done to a capture the user does not see.
            capture.selected = false;
        }
    }
}


const Capture* CaptureLibrary::find(const std::filesystem::path& filepath) const
{
    const auto it = std::find_if(_captures.begin(), _captures.end(), [&](const Capture& capture) {
        return capture.filepath == filepath;
    });

    return (it != _captures.end()) ? &*it : nullptr;
}


void CaptureLibrary::fileChanged(const std::filesystem::path& filepath)
{
    if (const Capture* found = find(filepath)) {
        _captures[found - _captures.data()].modifyTime = modifyTime(filepath);
    }
}


const Capture* CaptureLibrary::neighbour(const std::filesystem::path& filepath, int offset) const
{
    if (_shown.empty()) {
        return nullptr;
    }

    const Capture* current = find(filepath);

    if (!current) {
        return &_captures[offset > 0 ? _shown.front() : _shown.back()];
    }

    // The current capture itself may be hidden by the filter.
    const size_t index = current - _captures.data();

    if (offset > 0) {
        const auto it = std::upper_bound(_shown.begin(), _shown.end(), index);
        return (it != _shown.end()) ? &_captures[*it] : nullptr;
    }

    const auto it = std::lower_bound(_shown.begin(), _shown.end(), index);
    return (it != _shown.begin()) ? &_captures[*std::prev(it)] : nullptr;
}


void CaptureLibrary::clearSelection()
{
    for (Capture& capture : _captures) {
        capture.selected = false;
    }
}


size_t CaptureLibrary::selectionCount() const
{
    return std::count_if(_captures.begin(), _captures.end(), [](const Capture& capture) { return capture.selected; });
}


std::vector<Capture> CaptureLibrary::selectionOrShown() const
{
    const bool all = selectionCount() == 0;
    std::vector<Capture> captures;

    for (const size_t index : _shown) {
        if (all || _captures[index].selected) {
            captures.push_back(_captures[index]);
        }
    }

    return captures;
}


// ----------------------------------------------------------------------------
// Ratings
// ----------------------------------------------------------------------------

void CaptureLibrary::setRating(const std::vector<Capture>& captures, int rating)
{
    bool changed = false;

    for (const Capture& capture : captures) {
        const Capture* found = find(capture.filepath);

        if (found && found->rating != rating) {
            _captures[found - _captures.data()].rating = std::clamp(rating, 0, Capture::MaxRating);
            changed = true;
        }
    }

    if (changed) {
        applyFilter();
        saveRatings();
    }
}


CaptureLibrary::Ratings CaptureLibrary::loadRatings(const std::filesystem::path& folder)
{
    Ratings ratings;
    std::string text;

    try {
        text = io::readTextFile(folder / RatingsFileName);
    }
    catch (const std::exception&) {
        // No rating yet
        return ratings;
    }

    std::istringstream lines(text);
    std::string line;

    while (std::getline(lines, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }

        if (line.size() > 2 && line[0] >= '1' && line[0] <= '0' + Capture::MaxRating && line[1] == ' ') {
            ratings.push_back({ line.substr(2), line[0] - '0' });
        }
    }

    return ratings;
}


void CaptureLibrary::saveRatings() const
{
    std::string text;

    for (const Capture& capture : _captures) {
        if (capture.rating > 0) {
            text += std::to_string(capture.rating) + " " + capture.name + "\n";
        }
    }

    // Written aside, then moved in place: a failure never loses the ratings.
    io::replaceFile(_folder / RatingsFileName, [&](const std::filesystem::path& temporaryPath) {
        io::writeTextFile(temporaryPath, text);
    });
}


// ----------------------------------------------------------------------------
// Names
// ----------------------------------------------------------------------------

std::string CaptureLibrary::descriptiveName(const Capture& capture)
{
    std::string name = io::formatLocalTime(capture.time, "%Y-%m-%d %H%M%S");

    if (!capture.location.empty()) {
        name += " " + capture.location.name();
    }

    return io::validFileName(name);
}


std::filesystem::path CaptureLibrary::rename(const std::filesystem::path& filepath)
{
    const Capture* found = find(filepath);

    if (!found) {
        throw std::runtime_error("Not in the library: " + filepath.u8string());
    }

    Capture& capture = _captures[found - _captures.data()];
    const std::string stem = descriptiveName(capture);

    // Already renamed, maybe with a number.
    if (filepath.stem().u8string().compare(0, stem.size(), stem) == 0) {
        return filepath;
    }

    const std::filesystem::path renamed = io::uniquePath(filepath.parent_path(), stem, filepath.extension().u8string());

    std::filesystem::rename(filepath, renamed);

    capture.filepath = renamed;
    capture.name = renamed.filename().u8string();

    // The ratings go by name.
    if (capture.rating > 0) {
        saveRatings();
    }

    return renamed;
}
