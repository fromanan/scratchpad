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
  Handles user preferences (font, view, theme, background, icon, recent files) and window
  size and position storage and retrieval.
*/

#include "settings.h"
#include "core/globals.h"
#include "core/types.h"
#include "ui.h"
#include "editor.h"
#include "theme.h"
#include "background.h"
#include "file.h"
#include "commands.h"
#include "resource.h"
#include <windows.h>
#include <algorithm>
#include <string>

#define SETTINGS_KEY L"Software\\Scratchpad"
// Where settings lived before the app was renamed Scratchpad. Copied once, then left alone.
#define LEGACY_SETTINGS_KEY L"Software\\LegacyNotepad"
#define FONT_NAME_VALUE L"FontName"
#define FONT_SIZE_VALUE L"FontSize"
#define FONT_WEIGHT_VALUE L"FontWeight"
#define FONT_ITALIC_VALUE L"FontItalic"
#define FONT_UNDERLINE_VALUE L"FontUnderline"
#define ALWAYS_ON_TOP_VALUE L"AlwaysOnTop"
#define WINDOW_X_VALUE L"WindowX"
#define WINDOW_Y_VALUE L"WindowY"
#define WINDOW_WIDTH_VALUE L"WindowWidth"
#define WINDOW_HEIGHT_VALUE L"WindowHeight"
#define WINDOW_DPI_VALUE L"WindowDpi"
#define WINDOW_MAXIMIZED_VALUE L"WindowMaximized"
#define WORD_WRAP_VALUE L"WordWrap"
#define MATCH_CASE_VALUE L"MatchCase"
#define ZOOM_LEVEL_VALUE L"ZoomLevel"
#define STATUS_BAR_VALUE L"StatusBar"
#define THEME_VALUE L"Theme"
#define RECENT_FILE_VALUE_PREFIX L"RecentFile"
#define BG_IMAGE_VALUE L"BackgroundImage"
#define BG_ENABLED_VALUE L"BackgroundEnabled"
#define BG_POSITION_VALUE L"BackgroundPosition"
#define BG_OPACITY_VALUE L"BackgroundOpacity"
#define WINDOW_OPACITY_VALUE L"WindowOpacity"
#define CUSTOM_ICON_VALUE L"CustomIcon"
#define MIN_FONT_SIZE 8
#define MAX_FONT_SIZE 72
#define MAX_FONT_WEIGHT 1000
// The transparency dialog allows 10-100%, which is 25-255.
#define MIN_WINDOW_OPACITY 25
// Longest path the Unicode file APIs accept.
#define MAX_SETTING_PATH 32767

// Set while ApplySavedSettings runs, so re-applying a loaded value does not write it back.
static bool s_applyingSettings = false;

static bool ReadDword(HKEY hKey, const wchar_t *name, DWORD &value)
{
    DWORD data = 0;
    DWORD size = sizeof(data);
    if (RegGetValueW(hKey, nullptr, name, RRF_RT_REG_DWORD, nullptr, &data, &size) != ERROR_SUCCESS)
        return false;
    value = data;
    return true;
}

static bool ReadBool(HKEY hKey, const wchar_t *name, bool &value)
{
    DWORD data = 0;
    if (!ReadDword(hKey, name, data) || data > 1)
        return false;
    value = (data != 0);
    return true;
}

// Reads a non-empty REG_SZ of at most maxChars characters.
static bool ReadString(HKEY hKey, const wchar_t *name, size_t maxChars, std::wstring &value)
{
    DWORD size = 0;
    if (RegGetValueW(hKey, nullptr, name, RRF_RT_REG_SZ, nullptr, nullptr, &size) != ERROR_SUCCESS)
        return false;
    if (size < 2 * sizeof(wchar_t) || size > (maxChars + 1) * sizeof(wchar_t))
        return false;
    std::wstring buffer(size / sizeof(wchar_t) + 1, L'\0');
    size = static_cast<DWORD>(buffer.size() * sizeof(wchar_t));
    if (RegGetValueW(hKey, nullptr, name, RRF_RT_REG_SZ, nullptr, &buffer[0], &size) != ERROR_SUCCESS)
        return false;
    buffer.resize(wcsnlen(buffer.c_str(), buffer.size()));
    if (buffer.empty() || buffer.size() > maxChars)
        return false;
    value = buffer;
    return true;
}

static void WriteDword(HKEY hKey, const wchar_t *name, DWORD value)
{
    RegSetValueExW(hKey, name, 0, REG_DWORD, reinterpret_cast<const BYTE *>(&value), sizeof(value));
}

static void WriteBool(HKEY hKey, const wchar_t *name, bool value)
{
    WriteDword(hKey, name, value ? 1 : 0);
}

// Writes a REG_SZ, or deletes the value when the string is empty.
static void WriteString(HKEY hKey, const wchar_t *name, const std::wstring &value)
{
    if (value.empty() || value.size() > MAX_SETTING_PATH)
    {
        RegDeleteValueW(hKey, name);
        return;
    }
    RegSetValueExW(hKey, name, 0, REG_SZ,
                   reinterpret_cast<const BYTE *>(value.c_str()),
                   static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t)));
}

static std::wstring RecentFileValueName(size_t index)
{
    return RECENT_FILE_VALUE_PREFIX + std::to_wstring(index);
}

// Copies the settings saved under the old name into the new key, once. Only the process that
// creates the new key copies, so windows starting together can't copy over each other's changes.
// The old key is kept, so an older build still finds its settings.
static void MigrateLegacySettings()
{
    static bool done = false;
    if (done)
        return;
    done = true;

    HKEY legacy = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, LEGACY_SETTINGS_KEY, 0, KEY_READ, &legacy) != ERROR_SUCCESS)
        return;
    HKEY current = nullptr;
    DWORD disposition = 0;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, SETTINGS_KEY, 0, nullptr, 0, KEY_ALL_ACCESS, nullptr, &current, &disposition) == ERROR_SUCCESS)
    {
        if (disposition == REG_CREATED_NEW_KEY)
            RegCopyTreeW(legacy, nullptr, current);
        RegCloseKey(current);
    }
    RegCloseKey(legacy);
}

void LoadSettings(unsigned groups)
{
    MigrateLegacySettings();
    HKEY hKey;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, SETTINGS_KEY, 0, KEY_READ, &hKey) != ERROR_SUCCESS)
        return;

    DWORD value = 0;
    bool flag = false;
    std::wstring text;

    if (groups & SettingFont)
    {
        if (ReadString(hKey, FONT_NAME_VALUE, LF_FACESIZE - 1, text))
            g_state.fontName = text;
        if (ReadDword(hKey, FONT_SIZE_VALUE, value) && value >= MIN_FONT_SIZE && value <= MAX_FONT_SIZE)
            g_state.fontSize = static_cast<int>(value);
        if (ReadDword(hKey, FONT_WEIGHT_VALUE, value) && value <= MAX_FONT_WEIGHT)
            g_state.fontWeight = static_cast<int>(value);
        if (ReadBool(hKey, FONT_ITALIC_VALUE, flag))
            g_state.fontItalic = flag;
        if (ReadBool(hKey, FONT_UNDERLINE_VALUE, flag))
            g_state.fontUnderline = flag;
    }
    if (groups & SettingAlwaysOnTop)
    {
        if (ReadBool(hKey, ALWAYS_ON_TOP_VALUE, flag))
            g_state.alwaysOnTop = flag;
    }
    if (groups & SettingWordWrap)
    {
        if (ReadBool(hKey, WORD_WRAP_VALUE, flag))
            g_state.wordWrap = flag;
    }
    if (groups & SettingMatchCase)
    {
        if (ReadBool(hKey, MATCH_CASE_VALUE, flag))
            g_state.matchCase = flag;
    }
    if (groups & SettingZoom)
    {
        if (ReadDword(hKey, ZOOM_LEVEL_VALUE, value) && value >= ZOOM_MIN && value <= ZOOM_MAX)
            g_state.zoomLevel = static_cast<int>(value);
    }
    if (groups & SettingStatusBar)
    {
        if (ReadBool(hKey, STATUS_BAR_VALUE, flag))
            g_state.showStatusBar = flag;
    }
    if (groups & SettingTheme)
    {
        if (ReadDword(hKey, THEME_VALUE, value) && value <= static_cast<DWORD>(Theme::Dark))
            g_state.theme = static_cast<Theme>(value);
    }
    if (groups & SettingRecentFiles)
    {
        g_state.recentFiles.clear();
        for (size_t i = 0; i < MAX_RECENT_FILES; ++i)
        {
            if (!ReadString(hKey, RecentFileValueName(i).c_str(), MAX_SETTING_PATH, text))
                continue;
            if (std::find(g_state.recentFiles.begin(), g_state.recentFiles.end(), text) == g_state.recentFiles.end())
                g_state.recentFiles.push_back(text);
        }
    }
    if (groups & SettingBackgroundImage)
    {
        g_state.background.imagePath.clear();
        g_state.background.enabled = false;
        if (ReadString(hKey, BG_IMAGE_VALUE, MAX_SETTING_PATH, text))
        {
            g_state.background.imagePath = text;
            if (ReadBool(hKey, BG_ENABLED_VALUE, flag))
                g_state.background.enabled = flag;
        }
    }
    if (groups & SettingBackgroundPosition)
    {
        if (ReadDword(hKey, BG_POSITION_VALUE, value) && value <= static_cast<DWORD>(BgPosition::Fill))
            g_state.background.position = static_cast<BgPosition>(value);
    }
    if (groups & SettingBackgroundOpacity)
    {
        if (ReadDword(hKey, BG_OPACITY_VALUE, value) && value <= 255)
            g_state.background.opacity = static_cast<BYTE>(value);
    }
    if (groups & SettingWindowOpacity)
    {
        if (ReadDword(hKey, WINDOW_OPACITY_VALUE, value) && value >= MIN_WINDOW_OPACITY && value <= 255)
            g_state.windowOpacity = static_cast<BYTE>(value);
    }
    if (groups & SettingCustomIcon)
    {
        g_state.customIconPath.clear();
        if (ReadString(hKey, CUSTOM_ICON_VALUE, MAX_SETTING_PATH, text))
            g_state.customIconPath = text;
    }

    RegCloseKey(hKey);
}

void SaveSettings(unsigned groups)
{
    if (s_applyingSettings)
        return;
    HKEY hKey;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, SETTINGS_KEY, 0, nullptr, 0, KEY_READ | KEY_WRITE, nullptr, &hKey, nullptr) != ERROR_SUCCESS)
        return;

    if (groups & SettingFont)
    {
        WriteString(hKey, FONT_NAME_VALUE, g_state.fontName);
        WriteDword(hKey, FONT_SIZE_VALUE, static_cast<DWORD>(g_state.fontSize));
        WriteDword(hKey, FONT_WEIGHT_VALUE, static_cast<DWORD>(g_state.fontWeight));
        WriteBool(hKey, FONT_ITALIC_VALUE, g_state.fontItalic);
        WriteBool(hKey, FONT_UNDERLINE_VALUE, g_state.fontUnderline);
    }
    if (groups & SettingAlwaysOnTop)
        WriteBool(hKey, ALWAYS_ON_TOP_VALUE, g_state.alwaysOnTop);
    if (groups & SettingWordWrap)
        WriteBool(hKey, WORD_WRAP_VALUE, g_state.wordWrap);
    if (groups & SettingMatchCase)
        WriteBool(hKey, MATCH_CASE_VALUE, g_state.matchCase);
    if (groups & SettingZoom)
        WriteDword(hKey, ZOOM_LEVEL_VALUE, static_cast<DWORD>(g_state.zoomLevel));
    if (groups & SettingStatusBar)
        WriteBool(hKey, STATUS_BAR_VALUE, g_state.showStatusBar);
    if (groups & SettingTheme)
        WriteDword(hKey, THEME_VALUE, static_cast<DWORD>(g_state.theme));
    if (groups & SettingRecentFiles)
    {
        size_t count = 0;
        for (const auto &file : g_state.recentFiles)
        {
            if (count >= MAX_RECENT_FILES)
                break;
            WriteString(hKey, RecentFileValueName(count++).c_str(), file);
        }
        // Remove entries left over from a longer list.
        for (size_t i = count; i < MAX_RECENT_FILES; ++i)
            RegDeleteValueW(hKey, RecentFileValueName(i).c_str());
    }
    if (groups & SettingBackgroundImage)
    {
        WriteString(hKey, BG_IMAGE_VALUE, g_state.background.imagePath);
        WriteBool(hKey, BG_ENABLED_VALUE, g_state.background.enabled && !g_state.background.imagePath.empty());
    }
    if (groups & SettingBackgroundPosition)
        WriteDword(hKey, BG_POSITION_VALUE, static_cast<DWORD>(g_state.background.position));
    if (groups & SettingBackgroundOpacity)
        WriteDword(hKey, BG_OPACITY_VALUE, g_state.background.opacity);
    if (groups & SettingWindowOpacity)
        WriteDword(hKey, WINDOW_OPACITY_VALUE, g_state.windowOpacity);
    if (groups & SettingCustomIcon)
        WriteString(hKey, CUSTOM_ICON_VALUE, g_state.customIconPath);

    RegCloseKey(hKey);
}

void ApplySavedSettings()
{
    s_applyingSettings = true;
    HMENU hMenu = GetMenu(g_hwndMain);

    // Font and zoom.
    ApplyFont();

    CheckMenuItem(hMenu, IDM_FORMAT_WORDWRAP, MF_BYCOMMAND | (g_state.wordWrap ? MF_CHECKED : MF_UNCHECKED));
    ApplyWordWrap();

    CheckMenuItem(hMenu, IDM_VIEW_STATUSBAR, MF_BYCOMMAND | (g_state.showStatusBar ? MF_CHECKED : MF_UNCHECKED));
    ResizeControls();

    CheckMenuItem(hMenu, IDM_VIEW_ALWAYSONTOP, MF_BYCOMMAND | (g_state.alwaysOnTop ? MF_CHECKED : MF_UNCHECKED));
    if (g_state.alwaysOnTop)
        SetWindowPos(g_hwndMain, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);

    if (g_state.windowOpacity < 255)
    {
        SetWindowLongW(g_hwndMain, GWL_EXSTYLE, GetWindowLongW(g_hwndMain, GWL_EXSTYLE) | WS_EX_LAYERED);
        SetLayeredWindowAttributes(g_hwndMain, 0, g_state.windowOpacity, LWA_ALPHA);
    }

    // The position command IDs run in BgPosition order.
    const UINT checkedPos = IDM_VIEW_BG_POS_TOPLEFT + static_cast<UINT>(g_state.background.position);
    for (UINT id = IDM_VIEW_BG_POS_TOPLEFT; id <= IDM_VIEW_BG_POS_FILL; ++id)
        CheckMenuItem(hMenu, id, MF_BYCOMMAND | (id == checkedPos ? MF_CHECKED : MF_UNCHECKED));
    // A missing or unreadable image leaves the background off; the saved path is kept.
    if (g_state.background.enabled && !g_state.background.imagePath.empty())
        LoadBackgroundImage(g_state.background.imagePath);

    bool forgetIcon = false;
    if (!g_state.customIconPath.empty())
    {
        HICON hIcon = LoadCustomIcon(g_state.customIconPath.c_str());
        if (hIcon)
        {
            g_hCustomIcon = hIcon;
            SendMessageW(g_hwndMain, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(hIcon));
            SendMessageW(g_hwndMain, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(hIcon));
        }
        else
        {
            // Keep the class's default icon and stop trying this path.
            g_state.customIconPath.clear();
            forgetIcon = true;
        }
    }

    UpdateRecentFilesMenu();

    // Last, so the editor colours are set after the font. Also sets the Dark Mode check mark.
    ApplyTheme();

    s_applyingSettings = false;
    if (forgetIcon)
        SaveSettings(SettingCustomIcon);
}

// Whether the last window to close was maximized, as read by LoadWindowSettings.
static bool s_savedMaximized = false;

void LoadWindowSettings()
{
    MigrateLegacySettings();
    UINT savedDpi = 0;
    HKEY hKey;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, SETTINGS_KEY, 0, KEY_READ, &hKey) == ERROR_SUCCESS)
    {
        DWORD x = 0;
        DWORD size = sizeof(x);
        if (RegQueryValueExW(hKey, WINDOW_X_VALUE, nullptr, nullptr, reinterpret_cast<LPBYTE>(&x), &size) == ERROR_SUCCESS)
        {
            g_state.windowX = static_cast<int>(x);
        }
        DWORD y = 0;
        size = sizeof(y);
        if (RegQueryValueExW(hKey, WINDOW_Y_VALUE, nullptr, nullptr, reinterpret_cast<LPBYTE>(&y), &size) == ERROR_SUCCESS)
        {
            g_state.windowY = static_cast<int>(y);
        }
        DWORD width = 0;
        size = sizeof(width);
        if (RegQueryValueExW(hKey, WINDOW_WIDTH_VALUE, nullptr, nullptr, reinterpret_cast<LPBYTE>(&width), &size) == ERROR_SUCCESS)
        {
            if (width > 0)
            {
                g_state.windowWidth = static_cast<int>(width);
            }
        }
        DWORD height = 0;
        size = sizeof(height);
        if (RegQueryValueExW(hKey, WINDOW_HEIGHT_VALUE, nullptr, nullptr, reinterpret_cast<LPBYTE>(&height), &size) == ERROR_SUCCESS)
        {
            if (height > 0)
            {
                g_state.windowHeight = static_cast<int>(height);
            }
        }
        DWORD dpi = 0;
        size = sizeof(dpi);
        if (RegQueryValueExW(hKey, WINDOW_DPI_VALUE, nullptr, nullptr, reinterpret_cast<LPBYTE>(&dpi), &size) != ERROR_SUCCESS)
            dpi = 0;
        savedDpi = (dpi >= 48 && dpi <= 960) ? static_cast<UINT>(dpi) : 0;
        DWORD maximized = 0;
        size = sizeof(maximized);
        if (RegQueryValueExW(hKey, WINDOW_MAXIMIZED_VALUE, nullptr, nullptr, reinterpret_cast<LPBYTE>(&maximized), &size) == ERROR_SUCCESS)
            s_savedMaximized = maximized == 1;

        RegCloseKey(hKey);
    }
    RECT rc = {g_state.windowX, g_state.windowY, g_state.windowX + g_state.windowWidth, g_state.windowY + g_state.windowHeight};
    HMONITOR hMonitor = MonitorFromRect(&rc, MONITOR_DEFAULTTONULL);
    if (!hMonitor)
    {
        g_state.windowX = CW_USEDEFAULT;
        g_state.windowY = CW_USEDEFAULT;
    }
    // The size is saved in pixels. If that monitor's scaling has changed since (or the window now
    // opens on another monitor), keep the same size in scaled terms. Sizes saved before the DPI was
    // recorded are used as they are.
    if (savedDpi && g_state.windowWidth > 0 && g_state.windowHeight > 0)
    {
        const UINT dpiNow = GetMonitorDpi(hMonitor ? hMonitor : MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY));
        if (dpiNow != savedDpi)
        {
            g_state.windowWidth = MulDiv(g_state.windowWidth, static_cast<int>(dpiNow), static_cast<int>(savedDpi));
            g_state.windowHeight = MulDiv(g_state.windowHeight, static_cast<int>(dpiNow), static_cast<int>(savedDpi));
        }
    }
}

bool SavedWindowMaximized()
{
    return s_savedMaximized;
}

int NewWindowShowCommand(int nCmdShow)
{
    // Only a plain "show" request gives way to the saved state. A shortcut or caller that asks for
    // minimized, maximized or no activation is more specific and keeps its choice.
    if (s_savedMaximized && (nCmdShow == SW_SHOWNORMAL || nCmdShow == SW_SHOW || nCmdShow == SW_SHOWDEFAULT))
        return SW_SHOWMAXIMIZED;
    return nCmdShow;
}

void SaveWindowSettings()
{
    // Save the restored rectangle, not the maximized or minimized one, so the next window opens at
    // a usable size. A minimized window saves no maximized state and keeps the previous one.
    int maximized = -1;
    WINDOWPLACEMENT wp = {};
    wp.length = sizeof(wp);
    if (g_hwndMain && IsWindow(g_hwndMain) && GetWindowPlacement(g_hwndMain, &wp))
    {
        // rcNormalPosition is in workspace coordinates, measured from the work area, but
        // CreateWindowExW takes screen coordinates: with a taskbar on the top or left, saving it as
        // it is moves every new window by the taskbar's size. A normal window's rectangle is read
        // in screen coordinates directly; otherwise the restored one is shifted onto the screen.
        RECT rect = wp.rcNormalPosition;
        if (!IsIconic(g_hwndMain) && !IsZoomed(g_hwndMain))
        {
            GetWindowRect(g_hwndMain, &rect);
        }
        else
        {
            MONITORINFO mi = {};
            mi.cbSize = sizeof(mi);
            if (GetMonitorInfoW(MonitorFromWindow(g_hwndMain, MONITOR_DEFAULTTONEAREST), &mi))
                OffsetRect(&rect, mi.rcWork.left - mi.rcMonitor.left, mi.rcWork.top - mi.rcMonitor.top);
        }
        g_state.windowX = rect.left;
        g_state.windowY = rect.top;
        g_state.windowWidth = rect.right - rect.left;
        g_state.windowHeight = rect.bottom - rect.top;
        if (!IsIconic(g_hwndMain))
            maximized = IsZoomed(g_hwndMain) ? 1 : 0;
    }

    HKEY hKey;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, SETTINGS_KEY, 0, nullptr, 0, KEY_WRITE, nullptr, &hKey, nullptr) == ERROR_SUCCESS)
    {
        DWORD x = static_cast<DWORD>(g_state.windowX);
        RegSetValueExW(hKey, WINDOW_X_VALUE, 0, REG_DWORD,
                       reinterpret_cast<const BYTE *>(&x),
                       sizeof(x));

        DWORD y = static_cast<DWORD>(g_state.windowY);
        RegSetValueExW(hKey, WINDOW_Y_VALUE, 0, REG_DWORD,
                       reinterpret_cast<const BYTE *>(&y),
                       sizeof(y));

        DWORD width = static_cast<DWORD>(g_state.windowWidth);
        RegSetValueExW(hKey, WINDOW_WIDTH_VALUE, 0, REG_DWORD,
                       reinterpret_cast<const BYTE *>(&width),
                       sizeof(width));

        DWORD height = static_cast<DWORD>(g_state.windowHeight);
        RegSetValueExW(hKey, WINDOW_HEIGHT_VALUE, 0, REG_DWORD,
                       reinterpret_cast<const BYTE *>(&height),
                       sizeof(height));

        DWORD dpi = static_cast<DWORD>(g_state.dpi);
        RegSetValueExW(hKey, WINDOW_DPI_VALUE, 0, REG_DWORD,
                       reinterpret_cast<const BYTE *>(&dpi),
                       sizeof(dpi));

        if (maximized >= 0)
        {
            DWORD value = static_cast<DWORD>(maximized);
            RegSetValueExW(hKey, WINDOW_MAXIMIZED_VALUE, 0, REG_DWORD,
                           reinterpret_cast<const BYTE *>(&value),
                           sizeof(value));
        }

        RegCloseKey(hKey);
    }
}
