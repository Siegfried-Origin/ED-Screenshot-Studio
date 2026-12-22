#include <io/DateTime.h>

#include <cctype>


namespace {

// Reads a date matching the pattern, where '0' stands for a digit and '?' for
// any character. The digits are appended to the given string.
bool matchPattern(const std::string& text, size_t position, const char* pattern, std::string& digits)
{
    digits.clear();

    for (; *pattern; ++pattern, ++position) {
        if (position >= text.size()) {
            return false;
        }

        const char c = text[position];

        if (*pattern == '0') {
            if (!std::isdigit((unsigned char)c)) {
                return false;
            }

            digits += c;
        }
        else if (*pattern != '?' && *pattern != c) {
            return false;
        }
    }

    // Not the beginning of a longer number
    return position >= text.size() || !std::isdigit((unsigned char)text[position]);
}


bool isValid(const io::DateTime& dateTime)
{
    return dateTime.month >= 1 && dateTime.month <= 12
        && dateTime.day >= 1 && dateTime.day <= 31
        && dateTime.hours < 24
        && dateTime.minutes < 60
        && dateTime.seconds <= 60;
}

} // namespace


std::time_t io::timeFromUTC(const DateTime& dateTime)
{
    // Days since 1970-01-01 in the Gregorian calendar, with years starting in
    // March so that the leap day comes last.
    const int year = dateTime.year - (dateTime.month <= 2 ? 1 : 0);
    const int month = (dateTime.month + 9) % 12;
    const long long leapDays = year / 4 - year / 100 + year / 400;
    const long long days = 365LL * year + leapDays + (153 * month + 2) / 5 + dateTime.day - 1 - 719468;

    return (std::time_t)(((days * 24 + dateTime.hours) * 60 + dateTime.minutes) * 60 + dateTime.seconds);
}


std::time_t io::timeFromLocal(const DateTime& dateTime)
{
    std::tm tm = {};
    tm.tm_year  = dateTime.year - 1900;
    tm.tm_mon   = dateTime.month - 1;
    tm.tm_mday  = dateTime.day;
    tm.tm_hour  = dateTime.hours;
    tm.tm_min   = dateTime.minutes;
    tm.tm_sec   = dateTime.seconds;
    tm.tm_isdst = -1;   // Daylight saving time: up to the system

    return std::mktime(&tm);
}


std::optional<std::time_t> io::timeFromFile(const DateTime& nameTime, std::time_t fileTime)
{
    // Offsets from UTC are multiples of half an hour (but for a few places), in
    // this range.
    constexpr std::time_t OffsetStep = 1800;
    constexpr std::time_t MinOffset = -12 * 3600;
    constexpr std::time_t MaxOffset = 14 * 3600;

    // Time to write the file, and precision of the dates of some file systems
    constexpr std::time_t MaxDelay = 60;
    constexpr std::time_t Precision = 2;

    const std::time_t utc = timeFromUTC(nameTime);

    // Offset = utc - time, where time is slightly before fileTime
    const std::time_t minOffset = utc - fileTime - Precision;

    if (minOffset < MinOffset - MaxDelay || minOffset > MaxOffset) {
        return std::nullopt;
    }

    // Rounded up: the shifted value is positive
    const std::time_t offset = (minOffset + 48 * OffsetStep + OffsetStep - 1) / OffsetStep * OffsetStep - 48 * OffsetStep;

    if (offset - minOffset > MaxDelay) {
        return std::nullopt;
    }

    return utc - offset;
}


std::optional<io::DateTime> io::parseDateTime(const std::string& text)
{
    std::string digits;

    for (size_t i = 0; i < text.size(); ++i) {
        if (!std::isdigit((unsigned char)text[i]) || (i > 0 && std::isdigit((unsigned char)text[i - 1]))) {
            continue;
        }

        if (matchPattern(text, i, "0000-00-00?000000", digits) ||
            matchPattern(text, i, "0000-00-00?00?00?00", digits)) {
            const auto number = [&](size_t first, size_t count) { return std::stoi(digits.substr(first, count)); };

            const DateTime dateTime = {
                number(0, 4), number(4, 2), number(6, 2),
                number(8, 2), number(10, 2), number(12, 2)
            };

            if (isValid(dateTime)) {
                return dateTime;
            }
        }
    }

    return std::nullopt;
}


std::string io::formatLocalTime(std::time_t time, const char* format)
{
    std::tm tm = {};

#ifdef _WIN32
    localtime_s(&tm, &time);
#else
    localtime_r(&time, &tm);
#endif

    char text[64];
    return std::string(text, std::strftime(text, sizeof(text), format, &tm));
}
