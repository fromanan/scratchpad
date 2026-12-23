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

  Menu command handlers for File, Edit, Format, and View menu operations.
  Bridges user actions to core functionality modules.
*/

#pragma once
#include <windows.h>

extern PAGESETUPDLGW g_pageSetup;

HICON LoadCustomIcon(const wchar_t *path);
bool ConfirmDiscard();
void FileNew();
void FileOpen();
bool FileSave();
bool FileSaveAs();
void FilePrint();
void FilePageSetup();
void EditUndo();
void EditRedo();
void EditCut();
void EditCopy();
void EditPaste();
void EditDelete();
void EditSelectAll();
void EditTimeDate();
void FormatWordWrap();
void ViewZoomIn();
void ViewZoomOut();
void ViewZoomDefault();
void ViewStatusBar();
void ViewAlwaysOnTop();
void ViewChangeIcon();
void ViewResetIcon();
void HelpCheckUpdates();
