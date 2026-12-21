#pragma once

#include <string_view>
#include <unordered_map>


// Translations of a language, by English text.
using TranslationCatalog = std::unordered_map<std::string_view, const char*>;

const TranslationCatalog& frenchCatalog();
