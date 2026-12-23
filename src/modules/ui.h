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

#pragma once
#include <windows.h>
#include <string>

extern std::wstring g_statusTexts[4];

void UpdateTitle();
void UpdateStatus();
void SetupStatusBarParts();
void ResizeControls();

// DPI helpers. They use the per-monitor APIs where Windows has them (Windows 10 1607 and later,
// or 8.1 for monitors) and fall back to the system DPI on older versions.
constexpr UINT DefaultDpi = 96;
UINT GetWindowDpi(HWND hwnd);
UINT GetSystemDpi();
UINT GetMonitorDpi(HMONITOR monitor);
inline int ScaleForDpi(int value, UINT dpi) { return MulDiv(value, static_cast<int>(dpi), DefaultDpi); }
// Fills ncm with the system's non-client metrics (menu, status and caption fonts) for the given DPI.
bool GetNonClientMetricsForDpi(NONCLIENTMETRICSW &ncm, UINT dpi);
// Gives the status bar the system status font at g_state.dpi. Call after the DPI changes.
void ApplyStatusFont();
void ReleaseStatusFont();
