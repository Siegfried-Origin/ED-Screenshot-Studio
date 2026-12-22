#pragma once

#include <ctime>
#include <filesystem>
#include <string>
#include <vector>


namespace io
{
    // Place in the galaxy of Elite Dangerous. The unknown parts are empty.
    struct GameLocation
    {
        std::string system;
        std::string body;       // Star, planet, moon or ring
        std::string station;    // Station, fleet carrier or settlement

        bool empty() const { return system.empty(); }

        bool operator==(const GameLocation& other) const
        {
            return system == other.system && body == other.body && station == other.station;
        }

        // Known parts, from the largest to the smallest.
        std::vector<std::string> tags() const;

        // Text for the user, e.g. "Sol - Earth - Li Qing Jao". The system is
        // left out when the name of the body starts with it ("Nut A 3").
        std::string name() const;
    };


    // Journal of Elite Dangerous: log files, one or more per game session,
    // where the game writes what happens to the player. Tells where the player
    // was at a given time.
    //
    // The files are only read when needed, one session at a time.
    class GameJournal
    {
    public:
        explicit GameJournal(const std::filesystem::path& directory);

        // Directory where the game writes its journal. Empty when there is
        // none.
        static std::filesystem::path defaultDirectory();

        // Location of the player, empty when it is unknown or when the game was
        // not running. Asking for the times in order is faster.
        GameLocation locationAt(std::time_t time);

    private:
        // Files of a game session, in order.
        struct Session
        {
            std::time_t start = 0;
            std::vector<std::filesystem::path> files;
        };

        // Location of the player from the given time.
        struct Step
        {
            std::time_t time = 0;
            GameLocation location;
        };

        // Fills _steps from the files of a session.
        void readSession(const Session& session);

        std::vector<Session> _sessions;

        // Session in memory
        const Session* _currentSession = nullptr;
        std::vector<Step> _steps;
        std::time_t _lastEventTime = 0;

        // The game writes to its journal all the time: a capture taken long
        // after the last event is not from this session, which crashed.
        static constexpr std::time_t MaxSilence = 3600;
    };
}
