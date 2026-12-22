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

    // Exact time of a file named with a local date and time. The time zone of
    // the computer which wrote it may not be the one of this computer, and an
    // hour comes twice when the clocks go back: the difference with a date of the
    // file (creation or last change), which has no time zone, tells the offset.
    //
    // Empty if the date of the file is not the one of its name, for example when
    // it was changed later.
    std::optional<std::time_t> timeFromFile(const DateTime& nameTime, std::time_t fileTime);

    // Finds a date followed by a time in a file name, such as the ones of the
    // captures (Screenshot-2026-12-21-192217) and of the journal of the game
    // (Journal.2026-12-21T191615.01). Empty when there is none.
    std::optional<DateTime> parseDateTime(const std::string& text);

    // Local time, with the format of strftime().
    std::string formatLocalTime(std::time_t time, const char* format);
}
