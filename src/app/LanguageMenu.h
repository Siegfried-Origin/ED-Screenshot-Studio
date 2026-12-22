#pragma once


// Starts with the default language, and keeps the one the user chooses in the
// ImGui settings file, with the layout of the windows. To be called once,
// before the first frame.
void initLanguageSettings();

// Items choosing the language of the interface, for an open menu.
void languageMenuItems();
