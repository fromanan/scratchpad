#pragma once

#include <windows.h>
#include <string>

constexpr UINT_PTR RecoveryTimer = 1;

// What a starting window should do, decided from its command line and the recovery folder.
struct LaunchPlan
{
    bool quit = false;       // Nothing for this window to show: exit without showing it.
    bool background = false; // Reopened by Windows or by another window: do not take the focus.
    bool placed = false;     // placement holds where the window was when it last ran.
    WINDOWPLACEMENT placement{};
    std::wstring path;       // File to open once the window is shown.
    std::wstring warning;    // Shown once the window is on screen.
};

LaunchPlan StartRecovery(const std::wstring &argument);
void ShowLaunchWindow(HWND hwnd, const LaunchPlan &plan, int nCmdShow);
void RecoveryChanged();
void RecoveryTick();
bool FlushRecovery();
bool DiscardRecovery();
void CloseRecovery();
void RetireRecovery();
void ShowRecovery();
bool QueryEndSession(HWND hwnd);
void EndSession(HWND hwnd, bool ending);
bool SessionEnding();
