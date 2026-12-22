#pragma once


// Size of the window, kept between two runs.
struct WindowPlacement
{
    // Size of the window when it is not maximized
    int width = 0;
    int height = 0;

    bool maximized = false;

    // Placement of the last run, within the main display. The first time, the
    // window takes most of the display. SDL must be initialized.
    static WindowPlacement load();

    // Ignores the failures: the next run starts with the previous placement.
    void save() const;
};
