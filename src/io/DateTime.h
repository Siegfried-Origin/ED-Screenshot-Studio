#pragma once

#include <ctime>
#include <optional>
#include <string>


namespace io
{
    // Date and time without time zone, e.g. read from a file name.
    struct DateTime
    {
        int year    = 1970;
        int month   = 1;    // [1, 12]
        int day     = 1;    // [1, 31]
        int hours   = 0;
        int minutes = 0;
        int seconds = 0;
    };

    std::time_t timeFromUTC(const DateTime& dateTime);
    std::time_t timeFromLocal(const DateTime& dateTime);

    // Finds a date followed by a time in a file name, such as the ones of the
    // captures (Screenshot-2026-12-21-192217) and of the journal of the game
    // (Journal.2026-12-21T191615.01). Empty when there is none.
    std::optional<DateTime> parseDateTime(const std::string& text);

    // Local time, with the format of strftime().
    std::string formatLocalTime(std::time_t time, const char* format);
}
