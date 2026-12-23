#include "ImageMetadata.h"


namespace
{
    bool getLocalTime(std::time_t time, std::tm& local)
    {
#ifdef _WIN32
        return localtime_s(&local, &time) == 0;
#else
        return localtime_r(&time, &local) != nullptr;
#endif
    }


    bool getUtcTime(std::time_t time, std::tm& utc)
    {
#ifdef _WIN32
        return gmtime_s(&utc, &time) == 0;
#else
        return gmtime_r(&time, &utc) != nullptr;
#endif
    }
}


std::string ImageMetadata::getLocalDate() const
{
    std::tm local = {};
    char date[32];

    if (time == 0 || !getLocalTime(time, local) ||
        std::strftime(date, sizeof(date), "%Y:%m:%d %H:%M:%S", &local) == 0) {
        return {};
    }

    return date;
}


float ImageMetadata::getUtcOffset() const
{
    std::tm local = {};
    std::tm utc = {};

    if (!getLocalTime(time, local) || !getUtcTime(time, utc)) {
        return 0;
    }

    // They are one day apart at most
    int days = utc.tm_yday - local.tm_yday;

    if (utc.tm_year != local.tm_year) {
        days = utc.tm_year > local.tm_year ? 1 : -1;
    }

    return (float)(((days * 24 + utc.tm_hour - local.tm_hour) * 60 + utc.tm_min - local.tm_min) * 60 +
        utc.tm_sec - local.tm_sec);
}
