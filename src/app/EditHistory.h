#pragma once

#include <app/ImageSettings.h>

#include <string>
#include <vector>


// Undo / redo history of the settings of an image: the list of the states the
// image went through, from its opening to the last edit.
class EditHistory
{
public:
    struct Step
    {
        std::string name;
        ImageSettings settings;
    };

    // Starts a new history from the given settings.
    void reset(const ImageSettings& settings);

    // Adds an edit after the current step, dropping the undone ones. With
    // merge, the edit replaces the current step instead of following it.
    void commit(const std::string& name, const ImageSettings& settings, bool merge = false);

    bool canUndo() const { return _current > 0; }
    bool canRedo() const { return _current + 1 < _steps.size(); }

    // Moves to a step of the history and returns its settings. The step must
    // exist, see canUndo() and canRedo().
    const ImageSettings& undo() { return goTo(_current - 1); }
    const ImageSettings& redo() { return goTo(_current + 1); }
    const ImageSettings& goTo(size_t step);

    const std::vector<Step>& steps() const { return _steps; }
    size_t currentStep() const { return _current; }
    const ImageSettings& current() const { return _steps[_current].settings; }

private:
    std::vector<Step> _steps = { Step() };
    size_t _current = 0;

    // The oldest edits are forgotten beyond this number of steps.
    static constexpr size_t MaxSteps = 500;
};
