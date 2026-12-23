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

  Dialog box implementations for find, replace, goto, font selection, and more.
  Provides modeless and modal dialog creation with proper event handling.
*/

#pragma once
#include <windows.h>

// Dark-mode helpers shared by the app's dialogs (Find, Replace, Go To, Transparency, Background Opacity).
HBRUSH GetDialogBackgroundBrush();
HBRUSH GetDialogEditBrush();
bool DrawDarkDialogButton(const DRAWITEMSTRUCT *dis);
void MakeDialogButtonsOwnerDraw(HWND hDlg);
void ApplyDialogDarkMode(HWND hDlg);
// Handles WM_CTLCOLOREDIT/STATIC/BTN/DLG in dark mode; returns 0 (not handled) otherwise.
INT_PTR HandleDialogDarkColors(UINT msg, WPARAM wParam);

void DoFind(bool forward);
void EditFind();
void EditFindNext();
void EditFindPrev();
void EditReplace();
void EditGoto();
void FormatFont();
void ViewTransparency();
void HelpAbout();
INT_PTR CALLBACK FindDlgProc(HWND hDlg, UINT msg, WPARAM wParam, LPARAM lParam);
