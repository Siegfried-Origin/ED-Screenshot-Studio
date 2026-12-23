#include <io/GameJournal.h>
#include <io/DateTime.h>

#include <SDL3/SDL.h>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <limits>
#include <map>
#include <optional>
#include <string_view>
#include <utility>


using namespace io;


namespace {

// Each line of the journal is a JSON object. Only a few members of a few events
// are needed: they are looked up in the text, without building the whole tree.

// Position after the string starting at the given position.
size_t skipString(std::string_view text, size_t position)
{
    for (++position; position < text.size() && text[position] != '"'; ++position) {
        if (text[position] == '\\') {
            ++position;
        }
    }

    return std::min(position + 1, text.size());
}


// Raw value of a member of an object, empty without it. The members of the
// nested objects are ignored.
std::string_view findMember(std::string_view object, std::string_view name)
{
    int depth = 0;

    for (size_t i = 0; i < object.size();) {
        const char c = object[i];

        if (c == '"') {
            const size_t end = skipString(object, i);
            const std::string_view text = object.substr(i, end - i);
            i = end;

            if (depth == 1 && i < object.size() && object[i] == ':' && text.size() == name.size() + 2 && text.substr(1, name.size()) == name) {
                const size_t start = object.find_first_not_of(' ', i + 1);

                if (start == std::string_view::npos) {
                    return {};
                }

                const size_t valueEnd = (object[start] == '"') ? skipString(object, start) : object.find_first_of(",}", start);
                return object.substr(start, valueEnd - start);
            }

            continue;
        }

        if (c == '{' || c == '[') {
            ++depth;
        }
        else if (c == '}' || c == ']') {
            --depth;
        }

        ++i;
    }

    return {};
}


void appendUTF8(std::string& text, unsigned int codePoint)
{
    if (codePoint < 0x80) {
        text += (char)codePoint;
    }
    else if (codePoint < 0x800) {
        text += (char)(0xc0 | (codePoint >> 6));
        text += (char)(0x80 | (codePoint & 0x3f));
    }
    else {
        text += (char)(0xe0 | (codePoint >> 12));
        text += (char)(0x80 | ((codePoint >> 6) & 0x3f));
        text += (char)(0x80 | (codePoint & 0x3f));
    }
}


// Text of a string member, empty without it.
std::string findString(std::string_view object, std::string_view name)
{
    const std::string_view raw = findMember(object, name);
    std::string text;

    if (raw.size() < 2 || raw.front() != '"') {
        return text;
    }

    for (size_t i = 1; i + 1 < raw.size(); ++i) {
        if (raw[i] != '\\') {
            text += raw[i];
            continue;
        }

        const char escaped = raw[++i];

        if (escaped == 'u' && i + 5 < raw.size()) {
            appendUTF8(text, (unsigned int)std::strtoul(std::string(raw.substr(i + 1, 4)).c_str(), nullptr, 16));
            i += 4;
        }
        else {
            // The control characters have no use in a name.
            text += (escaped == 'n' || escaped == 't' || escaped == 'r') ? ' ' : escaped;
        }
    }

    return text;
}


// Name to show to the user: the names starting with '$' are identifiers, which
// come with their translation.
std::string findName(std::string_view object, const std::string& name)
{
    const std::string localised = findString(object, name + "_Localised");
    const std::string text = localised.empty() ? findString(object, name) : localised;

    return (!text.empty() && text.front() == '$') ? std::string() : text;
}


// Updates the location of the player with an event of the journal. Returns
// false when the event says nothing about it.
bool applyEvent(std::string_view event, std::string_view line, GameLocation& location)
{
    if (event == "Location" || event == "CarrierJump") {
        location = GameLocation();
        location.system = findString(line, "StarSystem");
        location.station = findName(line, "StationName");

        const std::string bodyType = findString(line, "BodyType");

        if (bodyType == "Station") {
            if (location.station.empty()) {
                location.station = findName(line, "Body");
            }
        }
        else if (bodyType != "Null" && !(event == "Location" && bodyType == "Star")) {
            // When the game starts in supercruise, the body is the star of the
            // system, however far it is.
            location.body = findName(line, "Body");
        }
    }
    else if (event == "FSDJump") {
        // The body is the star at the arrival: not a place to remember for the
        // whole flight.
        location = GameLocation();
        location.system = findString(line, "StarSystem");
    }
    else if (event == "StartJump" || event == "SupercruiseEntry") {
        location.body.clear();
        location.station.clear();
    }
    else if (event == "SupercruiseExit") {
        const bool atStation = findString(line, "BodyType") == "Station";

        (atStation ? location.station : location.body) = findName(line, "Body");
    }
    else if (event == "ApproachBody" || event == "Touchdown" || event == "Liftoff" ||
             event == "Embark" || event == "Disembark") {
        // On foot or on a station, the body can be missing or be the station.
        const std::string system = findString(line, "StarSystem");
        const std::string body = findName(line, "Body");
        const std::string station = findName(line, "StationName");

        if (!system.empty()) {
            location.system = system;
        }

        if (!station.empty()) {
            location.station = station;
        }

        if (!body.empty() && body != location.station) {
            location.body = body;
        }
    }
    else if (event == "LeaveBody") {
        location.body.clear();
        location.station.clear();
    }
    else if (event == "ApproachSettlement") {
        location.station = findName(line, "Name");

        const std::string body = findName(line, "BodyName");

        if (!body.empty()) {
            location.body = body;
        }
    }
    else if (event == "Docked") {
        location.system = findString(line, "StarSystem");
        location.station = findName(line, "StationName");
    }
    else if (event == "Shutdown") {
        location = GameLocation();
    }
    else {
        return false;
    }

    return true;
}


// Date and part of a journal file: Journal.2026-12-21T191615.01.log, or
// Journal.241130120807.01.log for the old versions of the game. The dates are in
// local time.
std::optional<DateTime> parseJournalFileName(const std::string& name)
{
    constexpr std::string_view PREFIX = "Journal.";
    constexpr size_t OLD_DATE_SIZE = 12;

    if (name.compare(0, PREFIX.size(), PREFIX) != 0) {
        return std::nullopt;
    }

    if (const std::optional<DateTime> dateTime = parseDateTime(name)) {
        return dateTime;
    }

    const std::string date = name.substr(PREFIX.size(), OLD_DATE_SIZE);

    if (date.size() < OLD_DATE_SIZE || !std::all_of(date.begin(), date.end(), [](unsigned char c) { return std::isdigit(c); })) {
        return std::nullopt;
    }

    const auto number = [&](size_t first) { return std::stoi(date.substr(first, 2)); };

    return DateTime{ 2000 + number(0), number(2), number(4), number(6), number(8), number(10) };
}


// Date of a journal file, empty for the other files.
std::optional<DateTime> journalFileDate(const std::filesystem::path& filepath)
{
    return (filepath.extension() == ".log") ? parseJournalFileName(filepath.stem().u8string()) : std::nullopt;
}


// From the Saved Games folder
std::filesystem::path journalSubdirectory()
{
    return std::filesystem::path("Frontier Developments") / "Elite Dangerous";
}


#ifndef WIN32

// Folders where Steam installs its games: its own one, and the ones added by
// the user, often on another drive.
std::vector<std::filesystem::path> steamLibraries(const std::filesystem::path& steam)
{
    std::vector<std::filesystem::path> libraries = { steam };

    // Lines such as: "path"  "/mnt/games/SteamLibrary"
    std::ifstream file(steam / "steamapps" / "libraryfolders.vdf");
    std::string line;

    while (std::getline(file, line)) {
        constexpr std::string_view KEY = "\"path\"";

        const size_t key = line.find(KEY);
        const size_t start = (key == std::string::npos) ? key : line.find('"', key + KEY.size());

        if (start == std::string::npos) {
            continue;
        }

        const size_t end = skipString(line, start);
        std::string path;

        for (size_t i = start + 1; i + 1 < end; ++i) {
            if (line[i] == '\\') {
                ++i;
            }

            path += line[i];
        }

        libraries.push_back(std::filesystem::u8path(path));
    }

    return libraries;
}


// Directories where the game, run by Proton, may write its journal.
std::vector<std::filesystem::path> protonDirectories(const std::filesystem::path& home)
{
    const std::filesystem::path savedGames =
        std::filesystem::path("steamapps") / "compatdata" / "359320" / "pfx" / "drive_c" / "users" / "steamuser" / "Saved Games";

    // Native, Flatpak and Snap packages of Steam
    const std::filesystem::path installations[] = {
        home / ".local" / "share" / "Steam",
        home / ".steam" / "steam",
        home / ".var" / "app" / "com.valvesoftware.Steam" / ".local" / "share" / "Steam",
        home / "snap" / "steam" / "common" / ".local" / "share" / "Steam"
    };

    std::vector<std::filesystem::path> directories;

    for (const std::filesystem::path& steam : installations) {
        for (const std::filesystem::path& library : steamLibraries(steam)) {
            directories.push_back(library / savedGames / journalSubdirectory());
        }
    }

    return directories;
}

#endif


constexpr std::string_view EVENT_MEMBER = "\"event\":\"";

// Time of a line of the journal, whose event is at the given position. The
// timestamp comes first, in UTC.
std::optional<std::time_t> parseEventTime(const std::string& line, size_t eventStart)
{
    if (eventStart == std::string::npos) {
        return std::nullopt;
    }

    const std::optional<DateTime> dateTime = parseDateTime(line.substr(0, eventStart));

    return dateTime ? std::optional<std::time_t>(timeFromUTC(*dateTime)) : std::nullopt;
}


// Time of the first event of a file, empty if it has none.
std::optional<std::time_t> readFirstEventTime(const std::filesystem::path& filepath)
{
    // The first lines may be damaged by a crash.
    constexpr int MAX_LINES = 10;

    std::ifstream file(filepath, std::ios::binary);
    std::string line;

    for (int i = 0; i < MAX_LINES && std::getline(file, line); ++i) {
        if (const std::optional<std::time_t> time = parseEventTime(line, line.find(EVENT_MEMBER))) {
            return time;
        }
    }

    return std::nullopt;
}

} // namespace


// ----------------------------------------------------------------------------
// GameLocation
// ----------------------------------------------------------------------------

std::vector<std::string> GameLocation::tags() const
{
    std::vector<std::string> tags;

    for (const std::string* tag : { &system, &body, &station }) {
        if (!tag->empty()) {
            tags.push_back(*tag);
        }
    }

    return tags;
}


std::string GameLocation::name() const
{
    const bool systemInBody = !system.empty() && body.compare(0, system.size(), system) == 0;

    std::string name = systemInBody ? body : system;

    if (!systemInBody && !body.empty()) {
        name += " - " + body;
    }

    if (!station.empty()) {
        name += " - " + station;
    }

    return name;
}


// ----------------------------------------------------------------------------
// GameJournal
// ----------------------------------------------------------------------------

GameJournal::GameJournal(const std::filesystem::path& directory)
{
    // Sorted by date, then by name: the parts of a session have the same date.
    std::map<std::time_t, std::vector<std::filesystem::path>> files;

    std::error_code error;

    for (std::filesystem::directory_iterator it(directory, error), end; !error && it != end; it.increment(error)) {
        if (const std::optional<DateTime> dateTime = journalFileDate(it->path())) {
            files[timeFromUTC(*dateTime)].push_back(it->path());
        }
    }

    for (auto& [nameTime, sessionFiles] : files) {
        std::sort(sessionFiles.begin(), sessionFiles.end());
        _sessions.push_back({ nameTime, std::nullopt, std::move(sessionFiles) });
    }
}


std::filesystem::path GameJournal::defaultDirectory()
{
#ifdef WIN32
    // Owned by SDL
    const char* savedGames = SDL_GetUserFolder(SDL_FOLDER_SAVEDGAMES);

    if (!savedGames) {
        return {};
    }

    return std::filesystem::u8path(savedGames) / journalSubdirectory();
#else
    // Owned by SDL
    const char* home = SDL_GetUserFolder(SDL_FOLDER_HOME);

    if (!home) {
        return {};
    }

    // A game moved to another library leaves its old journal behind: the last
    // directory where a file was created is the right one.
    std::filesystem::path found;
    std::filesystem::file_time_type foundTime;

    for (const std::filesystem::path& directory : protonDirectories(std::filesystem::u8path(home))) {
        if (!isJournalDirectory(directory)) {
            continue;
        }

        std::error_code error;
        const std::filesystem::file_time_type time = std::filesystem::last_write_time(directory, error);

        if (!error && (found.empty() || time > foundTime)) {
            found = directory;
            foundTime = time;
        }
    }

    return found;
#endif
}


bool GameJournal::isJournalDirectory(const std::filesystem::path& directory)
{
    std::error_code error;

    for (std::filesystem::directory_iterator it(directory, error), end; !error && it != end; it.increment(error)) {
        if (journalFileDate(it->path())) {
            return true;
        }
    }

    return false;
}


GameLocation GameJournal::locationAt(std::time_t time)
{
    const Session* session = findSession(time);

    if (!session) {
        return {};
    }

    if (_currentSession != session) {
        readSession(*session);
        _currentSession = session;
    }

    const auto step = std::upper_bound(_steps.begin(), _steps.end(), time,
        [](std::time_t time, const Step& step) { return time < step.time; });

    if (step == _steps.begin() || time > _lastEventTime + MaxSilence) {
        return {};
    }

    return std::prev(step)->location;
}


const GameJournal::Session* GameJournal::findSession(std::time_t time)
{
    // Largest offset of a time zone, and largest difference seen between the
    // name of a file and its first event, when the computer went to sleep.
    constexpr std::time_t MaxShift = 24 * 3600;

    auto it = std::upper_bound(_sessions.begin(), _sessions.end(), time + MaxShift,
        [](std::time_t time, const Session& session) { return time < session.nameTime; });

    const Session* found = nullptr;

    while (it != _sessions.begin()) {
        Session& session = *--it;

        // Too old to have started after the one found
        if (found && session.nameTime + MaxShift < *found->start) {
            break;
        }

        if (!session.start) {
            // Without any event, nothing can be found in it: never chosen.
            session.start = readFirstEventTime(session.files.front()).value_or(std::numeric_limits<std::time_t>::max());
        }

        if (*session.start <= time && (!found || *session.start > *found->start)) {
            found = &session;
        }
    }

    return found;
}


void GameJournal::readSession(const Session& session)
{
    _steps.clear();
    _lastEventTime = 0;

    GameLocation location;
    std::string line;

    for (const std::filesystem::path& filepath : session.files) {
        std::ifstream file(filepath, std::ios::binary);

        while (std::getline(file, line)) {
            const size_t eventStart = line.find(EVENT_MEMBER);
            const std::optional<std::time_t> time = parseEventTime(line, eventStart);

            if (!time) {
                continue;
            }

            _lastEventTime = *time;

            const size_t nameStart = eventStart + EVENT_MEMBER.size();
            const std::string_view event = std::string_view(line).substr(nameStart, line.find('"', nameStart) - nameStart);

            if (applyEvent(event, line, location) && (_steps.empty() || !(_steps.back().location == location))) {
                _steps.push_back({ _lastEventTime, location });
            }
        }
    }
}
