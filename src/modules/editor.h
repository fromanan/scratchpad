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

  Editor control functions for text manipulation, font rendering, and zoom control.
  Handles RichEdit control subclassing, word wrap, and cursor position tracking.
*/

#pragma once
#include <windows.h>
#include <string>
#include <utility>

std::wstring GetEditorText();
void SetEditorText(const std::wstring &text);
std::pair<int, int> GetCursorPos();
void ApplyFont();
void ApplyZoom();
void ApplyWordWrap();
void DeleteWordBackward();
void DeleteWordForward();
// Formatting the editor (font, colors, wrapping) makes RichEdit report EN_CHANGE, which would mark
// the document modified. Hold one of these while formatting to switch change notifications off.
class EditorFormatGuard
{
public:
    EditorFormatGuard();
    ~EditorFormatGuard();
    EditorFormatGuard(const EditorFormatGuard &) = delete;
    EditorFormatGuard &operator=(const EditorFormatGuard &) = delete;

private:
    LRESULT mask;
};

LRESULT CALLBACK EditorSubclassProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
