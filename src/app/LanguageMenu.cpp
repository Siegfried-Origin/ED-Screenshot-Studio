#include <app/LanguageMenu.h>

#include <app/Translation.h>

#include <imgui.h>
#include <imgui_internal.h>

#include <cstdio>


namespace {

// The default language is not saved: it still follows the installer and the
// system until the user chooses one.
bool _languageChosen = false;


void chooseLanguage(Language language)
{
    _languageChosen = true;
    setCurrentLanguage(language);
}

} // namespace


void initLanguageSettings()
{
    setCurrentLanguage(defaultLanguage());

    ImGuiSettingsHandler handler;
    handler.TypeName = "Language";
    handler.TypeHash = ImHashStr("Language");

    handler.ReadOpenFn = [](ImGuiContext*, ImGuiSettingsHandler* handler, const char*) -> void* {
        // ImGui skips the lines of the section when this is null
        return handler;
    };

    handler.ReadLineFn = [](ImGuiContext*, ImGuiSettingsHandler*, void*, const char* line) {
        char code[16] = "";

        if (std::sscanf(line, "Code=%15s", code) == 1) {
            if (const std::optional<Language> language = languageFromCode(code)) {
                chooseLanguage(*language);
            }
        }
    };

    handler.WriteAllFn = [](ImGuiContext*, ImGuiSettingsHandler* handler, ImGuiTextBuffer* buffer) {
        if (_languageChosen) {
            buffer->appendf("[%s][Main]\n", handler->TypeName);
            buffer->appendf("Code=%s\n\n", languageCode(currentLanguage()));
        }
    };

    ImGui::AddSettingsHandler(&handler);
}


void languageMenuItems()
{
    for (int i = 0; i < (int)Language::Count; ++i) {
        const Language language = (Language)i;

        // In the language itself, to be found from any other one
        if (ImGui::MenuItem(languageName(language), nullptr, language == currentLanguage())) {
            chooseLanguage(language);
            ImGui::MarkIniSettingsDirty();
        }
    }
}
