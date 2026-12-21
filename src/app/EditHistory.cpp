#include <app/EditHistory.h>


void EditHistory::reset(const ImageSettings& settings)
{
    _steps.clear();
    _steps.push_back({ "Open", settings });
    _current = 0;
}


void EditHistory::commit(const std::string& name, const ImageSettings& settings, bool merge)
{
    _steps.resize(_current + 1);

    // The first step is the opened image: never replaced.
    if (merge && _current > 0) {
        _steps.pop_back();
        --_current;

        // The merged edits cancel each other.
        if (settings == current()) {
            return;
        }
    }

    _steps.push_back({ name, settings });

    if (_steps.size() > MaxSteps) {
        _steps.erase(_steps.begin() + 1);
    }

    _current = _steps.size() - 1;
}


const ImageSettings& EditHistory::goTo(size_t step)
{
    _current = step;

    return current();
}
