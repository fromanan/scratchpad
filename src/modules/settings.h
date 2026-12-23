/*
   ▄████████  ▄██████▄     ▄████████  ▄█        ▄██████▄   ▄██████▄     ▄███████▄
  ███    ███ ███    ███   ███    ███ ███       ███    ███ ███    ███   ███    ███
  ███    █▀  ███    ███   ███    ███ ███       ███    ███ ███    ███   ███    ███
 ▄███▄▄▄     ███    ███  ▄███▄▄▄▄██▀ ███       ███    ███ ███    ███   ███    ███
▀▀███▀▀▀     ███    ███ ▀▀███▀▀▀▀▀   ███       ███    ███ ███    ███ ▀█████████▀
  ███        ███    ███ ▀███████████ ███       ███    ███ ███    ███   ███
  ███        ███    ███   ███    ███ ███▌    ▄ ███    ███ ███    ███   ███
  ███         ▀██████▀    ███    ███ █████▄▄██  ▀██████▀   ▀██████▀   ▄████▀
                          ███    ███ ▀

  Settings management for persisting user preferences via Windows Registry.
  Handles user preferences and window size and position storage and retrieval.
*/

#pragma once

// Groups of preferences that LoadSettings and SaveSettings can work on. Saving only the group
// that changed lets several open windows change different preferences without undoing each other.
enum SettingsGroup : unsigned
{
    SettingFont = 1u << 0,
    SettingAlwaysOnTop = 1u << 1,
    SettingWordWrap = 1u << 2,
    SettingZoom = 1u << 3,
    SettingStatusBar = 1u << 4,
    SettingTheme = 1u << 5,
    SettingRecentFiles = 1u << 6,
    SettingBackgroundImage = 1u << 7,
    SettingBackgroundPosition = 1u << 8,
    SettingBackgroundOpacity = 1u << 9,
    SettingWindowOpacity = 1u << 10,
    SettingCustomIcon = 1u << 11,
    SettingAll = (1u << 12) - 1
};

// Reads the given groups into g_state, ignoring missing or invalid values.
void LoadSettings(unsigned groups = SettingAll);
// Writes the given groups from g_state. Does nothing while ApplySavedSettings runs.
void SaveSettings(unsigned groups = SettingAll);
// Applies the loaded preferences to the main window and its controls. Call once from WM_CREATE.
void ApplySavedSettings();
void LoadWindowSettings();
void SaveWindowSettings();
