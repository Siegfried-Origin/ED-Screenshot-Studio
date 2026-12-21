#pragma once

#include <optional>
#include <string>


// Translation of the interface.
//
// The English text is the key of the translations: it is written in the code,
// and shown as is when a language has no translation for it. To add a language,
// add it to Language, and its catalog to Translation.cpp.

enum class Language : int
{
    English = 0,
    French,
    Count
};

// Name of a language, in this language.
const char* languageName(Language language);

// ISO 639-1 code of a language, and the language of a code or of a locale
// ("fr", "fr-CA", "fr_FR"), if it is supported.
const char* languageCode(Language language);
std::optional<Language> languageFromCode(const std::string& code);

// Language to use until the user chooses one: the one chosen in the installer,
// otherwise the one of the system, otherwise English.
Language defaultLanguage();

// Current language. It can be changed at any time.
Language currentLanguage();
void setCurrentLanguage(Language language);

// Translates a text. A format keeps the same arguments, in the same order.
// Safe to call from any thread.
const char* tr(const char* text);

// Translates what comes before the first ": " of a text, the rest being a name,
// a path or the cause of an error. Safe to call from any thread.
std::string trPrefix(const std::string& text);

// Translates the label of a widget, a window or a popup, optionally after an
// icon. Its ImGui ID stays the one of the English label, so changing the
// language keeps the state of the widgets and the layout of the windows. A
// "##" suffix is part of the ID, and is not translated.
//
// As ImGui itself, main thread only. The returned text stays valid.
const char* trLabel(const char* label);
const char* trLabel(const char* icon, const char* label);

// Translates the items of a combo, separated by zeros: "None\0Low\0". Main
// thread only. The returned text stays valid.
const char* trItems(const char* items);
