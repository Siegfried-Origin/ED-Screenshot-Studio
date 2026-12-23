#include "Overlay.h"

#include "util/FileUtil.h"

#include <windows.h>
#include <shellapi.h>

#include <cstdio>
#include <cstring>
#include <filesystem>


namespace
{
    const char* const FORMATS = "TIFF (32-bit float)\0OpenEXR (16-bit float, 32-bit depth)\0";
#ifdef EDSCREENSHOT_EXPERIMENTAL_CAMERA
    const char* const CAMERA_ROLLS = "Off\0Level horizon\0Portrait (vertical horizon)\0Fixed angle\0";
#endif


    // Name of a virtual key in the keyboard layout of the user, e.g. "F12"
    std::string getKeyName(uint32_t key)
    {
        LONG scanCode = (LONG)MapVirtualKeyW(key, MAPVK_VK_TO_VSC) << 16;

        // Keys of the navigation block share their scan codes with the numeric keypad
        switch (key) {
            case VK_INSERT: case VK_DELETE: case VK_HOME: case VK_END:
            case VK_PRIOR: case VK_NEXT: case VK_LEFT: case VK_RIGHT:
            case VK_UP: case VK_DOWN: case VK_DIVIDE: case VK_NUMLOCK:
                scanCode |= 1 << 24;
                break;
        }

        wchar_t name[64] = {};

        if (scanCode == 0 || GetKeyNameTextW(scanCode, name, 64) == 0) {
            char code[16];
            snprintf(code, sizeof(code), "Key 0x%02X", key);
            return code;
        }

        char utf8[256] = {};
        WideCharToMultiByte(CP_UTF8, 0, name, -1, utf8, sizeof(utf8), nullptr, nullptr);

        return utf8;
    }


    bool isModifier(uint32_t key)
    {
        return key == VK_SHIFT || key == VK_CONTROL || key == VK_MENU ||
            (key >= VK_LSHIFT && key <= VK_RMENU);
    }
}


bool Overlay::draw(reshade::api::effect_runtime* runtime, Config& config, const Status& status)
{
    bool changed = false;
    _framesSinceDraw = 0;

    ImGui::Text("ED Screenshot %s", EDSCREENSHOT_VERSION_STRING);
    ImGui::Separator();

    changed |= drawKey(runtime, config);

    int format = config.format == ImageFormat::Exr ? 1 : 0;

    if (ImGui::Combo("Format", &format, FORMATS)) {
        config.format = format == 1 ? ImageFormat::Exr : ImageFormat::Tiff;
        changed = true;
    }

    changed |= ImGui::Checkbox("Capture depth (Z-buffer)", &config.captureDepth);
    ImGui::SetItemTooltip("TIFF: second page named ZBuffer. OpenEXR: Z channel.\n"
        "Raw reverse-Z values: distance = 0.025 / depth (meters).");

    changed |= ImGui::Checkbox("Include UI (cockpit HUD and holograms)", &config.includeUi);
    ImGui::SetItemTooltip("Off: the world only, captured before the cockpit HUD and holograms are drawn.\n"
        "On: captured just before the bloom, with the HUD and holograms.\n"
        "Applies to the high resolution screenshots too.");

    changed |= ImGui::Checkbox("High resolution screenshots (Alt+F10)", &config.captureHd);
    ImGui::SetItemTooltip("Assembles the tiles of the game's high resolution screenshot on the GPU.");

    changed |= drawOutputFolder(config);

    ImGui::Separator();
#ifdef EDSCREENSHOT_EXPERIMENTAL_CAMERA
    changed |= drawCameraRoll(config, status);
#endif

    if (ImGui::Button("Log camera registers")) {
        _dumpRequested = true;
    }

    ImGui::SetItemTooltip("Writes the camera constants of the next frame to ReShade.log (diagnostics).");
    ImGui::Separator();

    if (ImGui::Button("Reset to defaults")) {
        const bool overlayDocked = config.overlayDocked;
        config = Config();
        config.overlayDocked = overlayDocked;
        _editingKey = false;
        _editingFolder = false;
        changed = true;
    }

    ImGui::Separator();

    if (!status.capture.empty()) {
        ImGui::TextUnformatted(status.capture.c_str());
    }

    if (!status.lastResult.empty()) {
        ImGui::TextWrapped("Last screenshot: %s", status.lastResult.c_str());
    }

    changed |= dock(config);

    return changed;
}


// ReShade only docks the windows of the add-ons when it creates its layout. An
// add-on installed later has a floating window: it is docked here, only once so
// that the user can still move it.
bool Overlay::dock(Config& config)
{
    if (config.overlayDocked) {
        return false;
    }

    if (!ImGui::IsWindowDocked()) {
        // Windows of ReShade, already drawn in this frame: this only reads where
        // they are. They have this ID in all the languages.
        for (const char* const neighbor : { "###addons", "###home" }) {
            ImGui::Begin(neighbor);
            const ImGuiID dockId = ImGui::GetWindowDockID();
            ImGui::End();

            if (dockId != 0) {
                // Moves the window in the next frame
                ImGui::SetNextWindowDockID(dockId, ImGuiCond_Always);
                ImGui::Begin(TITLE);
                ImGui::End();
                break;
            }
        }
    }

    config.overlayDocked = true;

    return true;
}


bool Overlay::takeKeyChanged()
{
    const bool keyChanged = _keyChanged;
    _keyChanged = false;

    return keyChanged;
}


void Overlay::onPresent()
{
    // The tab is drawn every frame while the overlay is open
    if (++_framesSinceDraw > 2) {
        _editingKey = false;
        _editingFolder = false;
    }
}


bool Overlay::takeDumpRequest()
{
    const bool dumpRequested = _dumpRequested;
    _dumpRequested = false;

    return dumpRequested;
}


#ifdef EDSCREENSHOT_EXPERIMENTAL_CAMERA
bool Overlay::takeCalibrationRequest()
{
    const bool calibrationRequested = _calibrationRequested;
    _calibrationRequested = false;

    return calibrationRequested;
}
#endif


bool Overlay::drawKey(reshade::api::effect_runtime* runtime, Config& config)
{
    bool changed = false;

    if (_editingKey) {
        // The next key pressed becomes the screenshot key, Escape cancels
        if (runtime->is_key_pressed(VK_ESCAPE)) {
            _editingKey = false;
        }

        for (uint32_t key = VK_BACK; key <= 0xFE && _editingKey; key++) {
            if (key != VK_ESCAPE && !isModifier(key) && runtime->is_key_pressed(key)) {
                config.screenshotKey = key;
                _editingKey = false;
                _keyChanged = true;
                changed = true;
            }
        }
    }

    const std::string label = _editingKey ? "Press a key... (Escape to cancel)" : getKeyName(config.screenshotKey);

    if (ImGui::Button(label.c_str(), ImVec2(ImGui::CalcItemWidth(), 0))) {
        _editingKey = !_editingKey;
    }

    ImGui::SameLine();
    ImGui::TextUnformatted("Screenshot key");

    return changed;
}


bool Overlay::drawOutputFolder(Config& config)
{
    bool changed = false;

    if (!_editingFolder) {
        strncpy_s(_folder, config.outputFolder.c_str(), _TRUNCATE);
    }

    const std::string defaultFolder = config.getOutputFolder().u8string();

    // Empty: default folder, shown as a hint
    ImGui::InputTextWithHint("Output folder", config.outputFolder.empty() ? defaultFolder.c_str() : "", _folder, sizeof(_folder));
    _editingFolder = ImGui::IsItemActive();

    if (ImGui::IsItemDeactivatedAfterEdit()) {
        config.outputFolder = _folder;
        changed = true;
    }

    ImGui::SetItemTooltip("Leave empty for %s", FileUtil::getDefaultScreenshotFolder().u8string().c_str());

    if (ImGui::Button("Open output folder")) {
        const std::filesystem::path folder = config.getOutputFolder();
        std::error_code ec;
        std::filesystem::create_directories(folder, ec);
        ShellExecuteW(nullptr, L"open", folder.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }

    return changed;
}


#ifdef EDSCREENSHOT_EXPERIMENTAL_CAMERA
bool Overlay::drawCameraRoll(Config& config, const Status& status)
{
    bool changed = false;

    int roll = (int)config.cameraRoll;

    if (ImGui::Combo("Camera roll", &roll, CAMERA_ROLLS)) {
        config.cameraRoll = (CameraRoll)roll;
        changed = true;
    }

    ImGui::SetItemTooltip("Rolls the game's camera around its forward axis while it renders.\n"
        "Level: the horizon is level on screen.\n"
        "Portrait: the horizon is vertical on screen, screenshots are rotated upright.\n"
        "Fixed angle: the camera is rolled by the angle below.\n"
        "Level and portrait need the up direction: calibrate it first.");

    if (config.cameraRoll == CameraRoll::Fixed) {
        changed |= ImGui::SliderFloat("Roll angle", &config.fixedRoll, -180.0f, 180.0f, "%.1f deg", 0);
    }

    if (ImGui::Button("Calibrate up")) {
        _calibrationRequested = true;
    }

    ImGui::SetItemTooltip("Finds the up direction of the place you are in (station, planet...).\n"
        "First look left and right with a camera that does not roll (on foot, or the\n"
        "free camera before rolling it), then click: the last seconds of camera motion are used.");

    if (!status.calibration.empty()) {
        ImGui::SameLine();
        ImGui::TextUnformatted(status.calibration.c_str());
    }

    if (!status.horizon.empty()) {
        ImGui::TextUnformatted(status.horizon.c_str());
    }

    return changed;
}
#endif
