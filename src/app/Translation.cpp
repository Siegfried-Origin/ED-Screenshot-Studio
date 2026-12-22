#include <app/Translation.h>

#include <app/TranslationCatalog.h>
#include <config.h>

#include <SDL3/SDL.h>

#ifdef WIN32
#include <windows.h>
#endif

#include <array>
#include <atomic>
#include <cstring>
#include <unordered_map>


namespace {

struct LanguageInfo
{
    const char* code;
    const char* name;
    const TranslationCatalog& (*catalog)();     // nullptr for English
};

constexpr LanguageInfo LANGUAGES[(int)Language::Count] = {
    { "en", "English",              nullptr },
    { "fr", "Fran\xc3\xa7" "ais",   frenchCatalog }
};

std::atomic<Language> _currentLanguage = Language::English;

// Texts built by trLabel() and trItems(), by source text. They are kept, as
// ImGui gets pointers to them: there are only a few hundreds of them.
using TextCache = std::unordered_map<std::string, std::string>;

std::array<TextCache, (int)Language::Count> _labels;
std::array<TextCache, (int)Language::Count> _items;


// Language chosen in the installer, see installer/EDScreenshotStudio.iss.
std::optional<Language> installedLanguage()
{
#ifdef WIN32
    // Installed for the current user, or for all of them
    for (HKEY root : { HKEY_CURRENT_USER, HKEY_LOCAL_MACHINE }) {
        char code[16] = "";
        DWORD size = sizeof(code);

        if (RegGetValueA(root, "Software\\" APP_NAME_STR, "Language", RRF_RT_REG_SZ, nullptr, code, &size) == ERROR_SUCCESS) {
            return languageFromCode(code);
        }
    }
#endif

    return std::nullopt;
}


std::optional<Language> systemLanguage()
{
    std::optional<Language> language;

    // Sorted by preference
    if (SDL_Locale** locales = SDL_GetPreferredLocales(nullptr)) {
        for (int i = 0; locales[i] && !language; ++i) {
            language = languageFromCode(locales[i]->language);
        }

        SDL_free(locales);
    }

    return language;
}

} // namespace


const char* languageName(Language language)
{
    return LANGUAGES[(int)language].name;
}


const char* languageCode(Language language)
{
    return LANGUAGES[(int)language].code;
}


std::optional<Language> languageFromCode(const std::string& code)
{
    const std::string language = code.substr(0, code.find_first_of("-_"));

    for (int i = 0; i < (int)Language::Count; ++i) {
        if (language == LANGUAGES[i].code) {
            return (Language)i;
        }
    }

    return std::nullopt;
}


Language defaultLanguage()
{
    if (const std::optional<Language> language = installedLanguage()) {
        return *language;
    }

    return systemLanguage().value_or(Language::English);
}


Language currentLanguage()
{
    return _currentLanguage;
}


void setCurrentLanguage(Language language)
{
    _currentLanguage = language;
}


const char* tr(const char* text)
{
    const LanguageInfo& language = LANGUAGES[(int)currentLanguage()];

    if (!language.catalog) {
        return text;
    }

    const TranslationCatalog& catalog = language.catalog();
    const auto translation = catalog.find(text);

    return (translation != catalog.end()) ? translation->second : text;
}


std::string trPrefix(const std::string& text)
{
    const size_t end = text.find(": ");

    if (end == std::string::npos) {
        return tr(text.c_str());
    }

    // The separator is translated too: there is a space before it in French
    return tr(text.substr(0, end + 2).c_str()) + text.substr(end + 2);
}


const char* trLabel(const char* label)
{
    return trLabel("", label);
}


const char* trLabel(const char* icon, const char* label)
{
    const std::string source = *icon ? std::string(icon) + " " + label : label;

    const auto [cached, inserted] = _labels[(int)currentLanguage()].try_emplace(source);
    std::string& result = cached->second;

    if (inserted) {
        const std::string text = std::string(label).substr(0, std::string(label).find("##"));
        const std::string translation = tr(text.c_str());

        if (translation == text) {
            result = source;
        }
        else {
            // ImGui only hashes what follows "###"
            result = (*icon ? std::string(icon) + " " : std::string()) + translation + "###" + source;
        }
    }

    return result.c_str();
}


const char* trItems(const char* items)
{
    // The items end with an empty one
    const char* end = items;

    while (*end) {
        end += std::strlen(end) + 1;
    }

    const auto [cached, inserted] = _items[(int)currentLanguage()].try_emplace(std::string(items, end));
    std::string& result = cached->second;

    if (inserted) {
        for (const char* item = items; item != end; item += std::strlen(item) + 1) {
            result += tr(item);
            result += '\0';
        }
    }

    return result.c_str();
}
