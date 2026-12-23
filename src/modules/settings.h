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
    SettingMatchCase = 1u << 12,
    SettingAll = (1u << 13) - 1
};

// Reads the given groups into g_state, ignoring missing or invalid values.
void LoadSettings(unsigned groups = SettingAll);
// Writes the given groups from g_state. Does nothing while ApplySavedSettings runs.
void SaveSettings(unsigned groups = SettingAll);
// Applies the loaded preferences to the main window and its controls. Call once from WM_CREATE.
void ApplySavedSettings();
// Reads the saved size, position and maximized state for a new window into g_state.
void LoadWindowSettings();
// Saves the main window's restored size and position, and whether it is maximized. A minimized
// window keeps the maximized state saved before.
void SaveWindowSettings();
// Whether the last window closed maximized. Valid after LoadWindowSettings.
bool SavedWindowMaximized();
// The show command for a new window: SW_SHOWMAXIMIZED when the last window closed maximized and
// nCmdShow is a plain show request, otherwise nCmdShow. Pass the result to ShowLaunchWindow, which
// only uses it for windows without their own placement.
int NewWindowShowCommand(int nCmdShow);
