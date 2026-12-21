#pragma once

#include <SDL3/SDL.h>


// Luminances of a display, in nits (cd/m2).
struct DisplayLuminance
{
    // True when the display is in HDR mode: it shows colors brighter than the
    // SDR white, up to the peak.
    bool hdr = false;

    // Luminance of the white of the SDR applications.
    float sdrWhite = 80.0f;

    // Brightest luminance of the display.
    float peak = 80.0f;

    // Peak relative to the SDR white, at least 1.
    float headroom() const { return (hdr && peak > sdrWhite) ? peak / sdrWhite : 1.0f; }

    bool operator==(const DisplayLuminance& other) const
    {
        return hdr == other.hdr && sdrWhite == other.sdrWhite && peak == other.peak;
    }

    bool operator!=(const DisplayLuminance& other) const { return !(*this == other); }
};


// Luminances of the display showing the window.
DisplayLuminance queryDisplayLuminance(SDL_Window* window);
