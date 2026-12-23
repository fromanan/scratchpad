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

  User interface functions for window title, status bar, and control layout.
  Manages window resizing, status bar parts, and UI state synchronization.
*/

#include "ui.h"
#include "core/globals.h"
#include "lang/lang.h"
#include "editor.h"
#include "file.h"
#include <commctrl.h>
#include <shlwapi.h>
#include <algorithm>
#include <string>

#ifdef __GNUC__
#pragma GCC diagnostic ignored "-Wcast-function-type"
#endif

namespace
{
HFONT statusFont = nullptr;

template <typename Function>
Function LoadFunction(const wchar_t *module, const char *name)
{
    HMODULE handle = GetModuleHandleW(module);
    if (!handle)
        handle = LoadLibraryW(module);
    return handle ? reinterpret_cast<Function>(GetProcAddress(handle, name)) : nullptr;
}
}

UINT GetSystemDpi()
{
    using Fn = UINT(WINAPI *)();
    static const auto getDpiForSystem = LoadFunction<Fn>(L"user32.dll", "GetDpiForSystem");
    if (getDpiForSystem)
        return getDpiForSystem();
    HDC screen = GetDC(nullptr);
    const int dpi = screen ? GetDeviceCaps(screen, LOGPIXELSY) : 0;
    if (screen)
        ReleaseDC(nullptr, screen);
    return dpi > 0 ? static_cast<UINT>(dpi) : DefaultDpi;
}

UINT GetWindowDpi(HWND hwnd)
{
    using Fn = UINT(WINAPI *)(HWND);
    static const auto getDpiForWindow = LoadFunction<Fn>(L"user32.dll", "GetDpiForWindow");
    const UINT dpi = (getDpiForWindow && hwnd) ? getDpiForWindow(hwnd) : 0;
    return dpi ? dpi : GetSystemDpi();
}

UINT GetMonitorDpi(HMONITOR monitor)
{
    using Fn = HRESULT(WINAPI *)(HMONITOR, int, UINT *, UINT *);
    static const auto getDpiForMonitor = LoadFunction<Fn>(L"shcore.dll", "GetDpiForMonitor");
    UINT x = 0, y = 0;
    if (getDpiForMonitor && monitor && SUCCEEDED(getDpiForMonitor(monitor, 0 /* MDT_EFFECTIVE_DPI */, &x, &y)) && y)
        return y;
    return GetSystemDpi();
}

bool GetNonClientMetricsForDpi(NONCLIENTMETRICSW &ncm, UINT dpi)
{
    using Fn = BOOL(WINAPI *)(UINT, UINT, PVOID, UINT, UINT);
    static const auto spiForDpi = LoadFunction<Fn>(L"user32.dll", "SystemParametersInfoForDpi");
    ncm = {};
    ncm.cbSize = sizeof(ncm);
    if (spiForDpi && spiForDpi(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0, dpi))
        return true;
    ncm = {};
    ncm.cbSize = sizeof(ncm);
    if (!SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0))
        return false;
    // Older Windows reports these at the system DPI; scale the fonts to the requested one.
    const UINT systemDpi = GetSystemDpi();
    for (LOGFONTW *font : {&ncm.lfCaptionFont, &ncm.lfSmCaptionFont, &ncm.lfMenuFont, &ncm.lfStatusFont, &ncm.lfMessageFont})
        font->lfHeight = MulDiv(font->lfHeight, static_cast<int>(dpi), static_cast<int>(systemDpi));
    return true;
}

void ApplyStatusFont()
{
    NONCLIENTMETRICSW ncm;
    if (!GetNonClientMetricsForDpi(ncm, g_state.dpi))
        return;
    HFONT font = CreateFontIndirectW(&ncm.lfStatusFont);
    if (!font)
        return;
    SendMessageW(g_hwndStatus, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
    if (statusFont)
        DeleteObject(statusFont);
    statusFont = font;
}

void ReleaseStatusFont()
{
    if (statusFont)
        DeleteObject(statusFont);
    statusFont = nullptr;
}

void UpdateTitle()
{
    const auto &lang = GetLangStrings();
    std::wstring filename = g_state.filePath.empty() ? lang.untitled : PathFindFileNameW(g_state.filePath.c_str());
    const std::wstring title = FormatLang(lang.titleFormat, {(g_state.modified ? L"*" : L"") + filename, lang.appName});
    SetWindowTextW(g_hwndMain, title.c_str());
}

void UpdateStatus()
{
    if (!g_state.showStatusBar)
    {
        ShowWindow(g_hwndStatus, SW_HIDE);
        return;
    }
    ShowWindow(g_hwndStatus, SW_SHOW);
    auto [line, col] = GetCaretLineColumn();
    const auto &lang = GetLangStrings();
    g_statusTexts[0] = FormatLang(lang.statusLnColFormat, {std::to_wstring(line), std::to_wstring(col)});
    g_statusTexts[1] = GetEncodingName(g_state.encoding);
    g_statusTexts[2] = GetLineEndingName(g_state.lineEnding);
    wchar_t buf[32];
    wsprintfW(buf, L" %d%% ", g_state.zoomLevel);
    g_statusTexts[3] = buf;
    for (int i = 0; i < 4; i++)
        SendMessageW(g_hwndStatus, SB_SETTEXTW, i | SBT_NOBORDERS, reinterpret_cast<LPARAM>(g_statusTexts[i].c_str()));
    InvalidateRect(g_hwndStatus, nullptr, TRUE);
}

void SetupStatusBarParts()
{
    RECT rc;
    GetClientRect(g_hwndMain, &rc);
    HDC hdc = GetDC(g_hwndStatus);
    HFONT hFont = reinterpret_cast<HFONT>(SendMessageW(g_hwndStatus, WM_GETFONT, 0, 0));
    HFONT old = reinterpret_cast<HFONT>(SelectObject(hdc, hFont ? hFont : reinterpret_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT))));
    auto textW = [&](const wchar_t *s)
    {
        SIZE sz{};
        GetTextExtentPoint32W(hdc, s, static_cast<int>(wcslen(s)), &sz);
        return sz.cx + ScaleForDpi(24, g_state.dpi);
    };
    int wZoom = textW(L" 500% ");
    // Wide enough for the longest name in the current language.
    const auto &lang = GetLangStrings();
    auto widest = [&](std::initializer_list<const std::wstring *> names)
    {
        int width = 0;
        for (const std::wstring *name : names)
            width = (std::max)(width, static_cast<int>(textW((L" " + *name + L" ").c_str())));
        return width;
    };
    int wLE = widest({&lang.lineEndingCRLF, &lang.lineEndingLF, &lang.lineEndingCR});
    int wEnc = widest({&lang.encodingUTF8, &lang.encodingUTF8BOM, &lang.encodingUTF16LE, &lang.encodingUTF16BE, &lang.encodingANSI});
    SelectObject(hdc, old);
    ReleaseDC(g_hwndStatus, hdc);
    int w = rc.right;
    int parts[4] = {w - (wEnc + wLE + wZoom), w - (wLE + wZoom), w - wZoom, -1};
    SendMessageW(g_hwndStatus, SB_SETPARTS, 4, reinterpret_cast<LPARAM>(parts));
}

void ResizeControls()
{
    RECT rc;
    GetClientRect(g_hwndMain, &rc);
    int statusH = 0;
    if (g_state.showStatusBar)
    {
        ShowWindow(g_hwndStatus, SW_SHOW);
        SendMessageW(g_hwndStatus, WM_SIZE, 0, 0);
        RECT rs;
        GetWindowRect(g_hwndStatus, &rs);
        statusH = rs.bottom - rs.top;
    }
    else
        ShowWindow(g_hwndStatus, SW_HIDE);
    MoveWindow(g_hwndEditor, 0, 0, rc.right, rc.bottom - statusH, TRUE);
    SetupStatusBarParts();
}
