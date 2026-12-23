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
// Number of characters in the editor, counted the way RichEdit character positions count them.
LONG GetEditorTextLength();
// Text between two character positions (fewer characters if the range runs past the end).
std::wstring GetEditorTextRange(LONG cpMin, LONG cpMax);
// One-based line and column of the caret.
std::pair<int, int> GetCaretLineColumn();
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
