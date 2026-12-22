#pragma once

#include "ReShade.h"

#include <string>


// Messages written to ReShade's log (ReShade.log next to the game)
namespace Log
{
    inline void info(const std::string& message)
    {
        reshade::log::message(reshade::log::level::info, ("EDScreenshot: " + message).c_str());
    }


    inline void warning(const std::string& message)
    {
        reshade::log::message(reshade::log::level::warning, ("EDScreenshot: " + message).c_str());
    }


    inline void error(const std::string& message)
    {
        reshade::log::message(reshade::log::level::error, ("EDScreenshot: " + message).c_str());
    }
}
