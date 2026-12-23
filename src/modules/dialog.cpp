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

#include "dialog.h"
#include "core/globals.h"
#include "editor.h"
#include "ui.h"
#include "theme.h"
#include "settings.h"
#include "lang/lang.h"
#include "resource.h"
#include <commdlg.h>
#include <richedit.h>
#include <uxtheme.h>
#include <algorithm>

HBRUSH GetDialogBackgroundBrush()
{
    static HBRUSH brush = CreateSolidBrush(RGB(32, 32, 32));
    return brush;
}

HBRUSH GetDialogEditBrush()
{
    static HBRUSH brush = CreateSolidBrush(RGB(45, 45, 45));
    return brush;
}

bool DrawDarkDialogButton(const DRAWITEMSTRUCT *dis)
{
    if (!IsDarkMode() || !dis || dis->CtlType != ODT_BUTTON)
        return false;

    COLORREF bgColor = (dis->itemState & ODS_SELECTED) ? RGB(70, 70, 70) : RGB(56, 56, 56);
    COLORREF borderColor = RGB(95, 95, 95);
    COLORREF textColor = (dis->itemState & ODS_DISABLED) ? RGB(140, 140, 140) : RGB(240, 240, 240);

    HBRUSH bgBrush = CreateSolidBrush(bgColor);
    FillRect(dis->hDC, &dis->rcItem, bgBrush);
    DeleteObject(bgBrush);

    HBRUSH borderBrush = CreateSolidBrush(borderColor);
    FrameRect(dis->hDC, &dis->rcItem, borderBrush);
    DeleteObject(borderBrush);

    wchar_t text[128] = {};
    GetWindowTextW(dis->hwndItem, text, 128);
    RECT textRect = dis->rcItem;
    SetBkMode(dis->hDC, TRANSPARENT);
    SetTextColor(dis->hDC, textColor);
    DrawTextW(dis->hDC, text, -1, &textRect, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    if (dis->itemState & ODS_FOCUS)
    {
        RECT focusRect = dis->rcItem;
        InflateRect(&focusRect, -4, -4);
        DrawFocusRect(dis->hDC, &focusRect);
    }
    return true;
}

void MakeDialogButtonsOwnerDraw(HWND hDlg)
{
    if (!IsDarkMode())
        return;
    wchar_t cls[16] = {};
    for (HWND h = GetWindow(hDlg, GW_CHILD); h; h = GetWindow(h, GW_HWNDNEXT))
    {
        if (GetClassNameW(h, cls, 16) > 0 && lstrcmpiW(cls, L"Button") == 0)
        {
            LONG_PTR style = GetWindowLongPtrW(h, GWL_STYLE);
            const LONG_PTR type = style & BS_TYPEMASK;
            if (type == BS_PUSHBUTTON || type == BS_DEFPUSHBUTTON)
            {
                // Only push buttons: an owner-drawn check box would lose its check mark.
                SetWindowLongPtrW(h, GWL_STYLE, (style & ~BS_TYPEMASK) | BS_OWNERDRAW);
                InvalidateRect(h, nullptr, TRUE);
            }
            else if (type == BS_CHECKBOX || type == BS_AUTOCHECKBOX)
            {
                // A themed check box draws its label in the theme's text colour and ignores
                // WM_CTLCOLORSTATIC, which is dark on dark here. Unthemed, it uses the colours
                // HandleDialogDarkColors sets.
                SetWindowTheme(h, L"", L"");
            }
        }
    }
}

void ApplyDialogDarkMode(HWND hDlg)
{
    if (!IsDarkMode())
        return;
    SetTitleBarDark(hDlg, TRUE);
    SetWindowTheme(hDlg, L"DarkMode_Explorer", nullptr);
    for (HWND h = GetWindow(hDlg, GW_CHILD); h; h = GetWindow(h, GW_HWNDNEXT))
        SetWindowTheme(h, L"DarkMode_Explorer", nullptr);
    MakeDialogButtonsOwnerDraw(hDlg);
}

INT_PTR HandleDialogDarkColors(UINT msg, WPARAM wParam)
{
    if (!IsDarkMode())
        return 0;
    HDC hdc = reinterpret_cast<HDC>(wParam);
    switch (msg)
    {
    case WM_CTLCOLOREDIT:
        SetTextColor(hdc, RGB(240, 240, 240));
        SetBkColor(hdc, RGB(45, 45, 45));
        return reinterpret_cast<INT_PTR>(GetDialogEditBrush());
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLORBTN:
    case WM_CTLCOLORDLG:
        SetTextColor(hdc, RGB(240, 240, 240));
        SetBkColor(hdc, RGB(32, 32, 32));
        return reinterpret_cast<INT_PTR>(GetDialogBackgroundBrush());
    }
    return 0;
}

static INT_PTR CALLBACK TransparencyDlgProc(HWND hDlg, UINT msg, WPARAM wParam, LPARAM lParam)
{
    switch (msg)
    {
    case WM_INITDIALOG:
    {
        const auto &lang = GetLangStrings();
        SetWindowTextW(hDlg, lang.dialogTransparency.c_str());
        SetDlgItemTextW(hDlg, IDC_DLG_VALUE_LABEL, lang.dialogOpacityLabel.c_str());
        SetDlgItemTextW(hDlg, IDOK, lang.dialogOK.c_str());
        SetDlgItemTextW(hDlg, IDCANCEL, lang.dialogCancel.c_str());
        SetDlgItemInt(hDlg, IDC_DLG_VALUE, g_state.windowOpacity * 100 / 255, FALSE);
        ApplyDialogDarkMode(hDlg);
        return TRUE;
    }
    case WM_COMMAND:
        if (LOWORD(wParam) == IDOK)
        {
            int val = static_cast<int>(GetDlgItemInt(hDlg, IDC_DLG_VALUE, nullptr, FALSE));
            val = (val < 10) ? 10 : (val > 100) ? 100
                                                : val;
            g_state.windowOpacity = static_cast<BYTE>(val * 255 / 100);
            SetWindowLongW(g_hwndMain, GWL_EXSTYLE, GetWindowLongW(g_hwndMain, GWL_EXSTYLE) | WS_EX_LAYERED);
            SetLayeredWindowAttributes(g_hwndMain, 0, g_state.windowOpacity, LWA_ALPHA);
            SaveSettings(SettingWindowOpacity);
            EndDialog(hDlg, IDOK);
            return TRUE;
        }
        if (LOWORD(wParam) == IDCANCEL)
        {
            EndDialog(hDlg, IDCANCEL);
            return TRUE;
        }
        break;
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLORBTN:
    case WM_CTLCOLORDLG:
        return HandleDialogDarkColors(msg, wParam);
    case WM_DRAWITEM:
        if (DrawDarkDialogButton(reinterpret_cast<const DRAWITEMSTRUCT *>(lParam)))
            return TRUE;
        break;
    }
    return FALSE;
}

// Searches the editor for `what` with EM_FINDTEXTEXW, honouring Match case. The search starts at
// `from` and runs forward to `to` (-1 for the end of the text), or backward to `to` when `forward`
// is false (then `from` >= `to`). On a match, `found` receives its range.
static bool FindInEditor(const std::wstring &what, LONG from, LONG to, bool forward, CHARRANGE &found)
{
    FINDTEXTEXW ft = {};
    ft.chrg.cpMin = from;
    ft.chrg.cpMax = to;
    ft.lpstrText = what.c_str();
    WPARAM flags = 0;
    if (forward)
        flags |= FR_DOWN;
    if (g_state.matchCase)
        flags |= FR_MATCHCASE;
    if (SendMessageW(g_hwndEditor, EM_FINDTEXTEXW, flags, reinterpret_cast<LPARAM>(&ft)) < 0)
        return false;
    found = ft.chrgText;
    return true;
}

void DoFind(bool forward)
{
    if (g_state.findText.empty())
        return;
    CHARRANGE sel = {};
    SendMessageW(g_hwndEditor, EM_EXGETSEL, 0, reinterpret_cast<LPARAM>(&sel));
    CHARRANGE found = {};
    bool ok = false;
    if (forward)
    {
        // From the end of the selection to the end of the text, then once more from the top.
        ok = FindInEditor(g_state.findText, sel.cpMax, -1, true, found) ||
             FindInEditor(g_state.findText, 0, -1, true, found);
    }
    else
    {
        // From the start of the selection back to the top, then once more from the end.
        ok = (sel.cpMin > 0 && FindInEditor(g_state.findText, sel.cpMin, 0, false, found)) ||
             FindInEditor(g_state.findText, GetEditorTextLength(), 0, false, found);
    }
    if (ok)
    {
        SendMessageW(g_hwndEditor, EM_SETSEL, found.cpMin, found.cpMax);
        SendMessageW(g_hwndEditor, EM_SCROLLCARET, 0, 0);
    }
    else
    {
        const auto &lang = GetLangStrings();
        MessageBoxW(g_hwndMain, FormatLang(lang.msgCannotFindFormat, {g_state.findText}).c_str(), lang.appName.c_str(), MB_ICONINFORMATION);
    }
}

// True when the selection is exactly a match for the find text. It asks RichEdit to search from the
// selection's start, so it agrees with Find Next about what matches (including case folding).
static bool SelectionMatchesFind()
{
    CHARRANGE sel = {};
    SendMessageW(g_hwndEditor, EM_EXGETSEL, 0, reinterpret_cast<LPARAM>(&sel));
    if (sel.cpMin == sel.cpMax)
        return false;
    CHARRANGE found = {};
    return FindInEditor(g_state.findText, sel.cpMin, -1, true, found) &&
           found.cpMin == sel.cpMin && found.cpMax == sel.cpMax;
}

static void ReplaceAll()
{
    // Read the document once, in RichEdit's own character positions, and build the replaced text
    // from the matches RichEdit finds.
    const LONG length = GetEditorTextLength();
    const std::wstring text = GetEditorTextRange(0, length);
    const LONG textLength = static_cast<LONG>(text.size());
    std::wstring newText;
    newText.reserve(text.size());
    LONG last = 0;
    CHARRANGE found = {};
    while (last < textLength && FindInEditor(g_state.findText, last, -1, true, found))
    {
        if (found.cpMin < last || found.cpMax <= found.cpMin || found.cpMax > textLength)
            break;
        newText.append(text, static_cast<size_t>(last), static_cast<size_t>(found.cpMin - last));
        newText += g_state.replaceText;
        last = found.cpMax;
    }
    if (last == 0)
        return;
    newText.append(text, static_cast<size_t>(last), std::wstring::npos);
    if (newText == text)
        return;
    // Replace the whole document as one selection edit so a single Undo restores it.
    DWORD selStart = 0;
    SendMessageW(g_hwndEditor, EM_GETSEL, reinterpret_cast<WPARAM>(&selStart), 0);
    SendMessageW(g_hwndEditor, EM_SETSEL, 0, -1);
    SendMessageW(g_hwndEditor, EM_REPLACESEL, TRUE, reinterpret_cast<LPARAM>(newText.c_str()));
    const DWORD caret = (std::min)(selStart, static_cast<DWORD>(newText.size()));
    SendMessageW(g_hwndEditor, EM_SETSEL, caret, caret);
    SendMessageW(g_hwndEditor, EM_SCROLLCARET, 0, 0);
}

static std::wstring GetDlgItemString(HWND hDlg, int id)
{
    HWND item = GetDlgItem(hDlg, id);
    std::wstring text(static_cast<size_t>(GetWindowTextLengthW(item)), L'\0');
    if (!text.empty())
        GetWindowTextW(item, &text[0], static_cast<int>(text.size()) + 1);
    return text;
}

INT_PTR CALLBACK FindDlgProc(HWND hDlg, UINT msg, WPARAM wParam, LPARAM lParam)
{
    switch (msg)
    {
    case WM_INITDIALOG:
    {
        const auto &lang = GetLangStrings();
        const bool replace = GetDlgItem(hDlg, IDC_DLG_REPLACE_TEXT) != nullptr;
        SetWindowTextW(hDlg, (replace ? lang.dialogFindReplace : lang.dialogFind).c_str());
        SetDlgItemTextW(hDlg, IDC_DLG_FIND_LABEL, lang.dialogFindLabel.c_str());
        SetDlgItemTextW(hDlg, IDC_DLG_FIND_TEXT, g_state.findText.c_str());
        SetDlgItemTextW(hDlg, IDOK, lang.dialogFindNext.c_str());
        SetDlgItemTextW(hDlg, IDCANCEL, lang.dialogClose.c_str());
        SetDlgItemTextW(hDlg, IDC_DLG_MATCH_CASE, lang.dialogMatchCase.c_str());
        // Another window may have changed it since this one started.
        LoadSettings(SettingMatchCase);
        CheckDlgButton(hDlg, IDC_DLG_MATCH_CASE, g_state.matchCase ? BST_CHECKED : BST_UNCHECKED);
        // Lift the edit controls' default limit (32,767 characters) on what can be typed.
        SendDlgItemMessageW(hDlg, IDC_DLG_FIND_TEXT, EM_SETLIMITTEXT, 0, 0);
        if (replace)
        {
            SetDlgItemTextW(hDlg, IDC_DLG_REPLACE_LABEL, lang.dialogReplaceLabel.c_str());
            SetDlgItemTextW(hDlg, IDC_DLG_REPLACE_TEXT, g_state.replaceText.c_str());
            SendDlgItemMessageW(hDlg, IDC_DLG_REPLACE_TEXT, EM_SETLIMITTEXT, 0, 0);
            SetDlgItemTextW(hDlg, IDC_DLG_REPLACE, lang.dialogReplace.c_str());
            SetDlgItemTextW(hDlg, IDC_DLG_REPLACE_ALL, lang.dialogReplaceAll.c_str());
        }
        ApplyDialogDarkMode(hDlg);
        return TRUE;
    }
    case WM_COMMAND:
        switch (LOWORD(wParam))
        {
        case IDOK:
            g_state.findText = GetDlgItemString(hDlg, IDC_DLG_FIND_TEXT);
            DoFind(true);
            return TRUE;
        case IDCANCEL:
            DestroyWindow(hDlg);
            return TRUE;
        case IDC_DLG_MATCH_CASE:
            if (HIWORD(wParam) == BN_CLICKED)
            {
                g_state.matchCase = IsDlgButtonChecked(hDlg, IDC_DLG_MATCH_CASE) == BST_CHECKED;
                SaveSettings(SettingMatchCase);
            }
            return TRUE;
        case IDC_DLG_REPLACE:
            g_state.findText = GetDlgItemString(hDlg, IDC_DLG_FIND_TEXT);
            g_state.replaceText = GetDlgItemString(hDlg, IDC_DLG_REPLACE_TEXT);
            if (g_state.findText.empty())
                return TRUE;
            if (SelectionMatchesFind())
                SendMessageW(g_hwndEditor, EM_REPLACESEL, TRUE, reinterpret_cast<LPARAM>(g_state.replaceText.c_str()));
            DoFind(true);
            return TRUE;
        case IDC_DLG_REPLACE_ALL:
            g_state.findText = GetDlgItemString(hDlg, IDC_DLG_FIND_TEXT);
            g_state.replaceText = GetDlgItemString(hDlg, IDC_DLG_REPLACE_TEXT);
            if (g_state.findText.empty())
                return TRUE;
            ReplaceAll();
            return TRUE;
        }
        break;
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLORBTN:
    case WM_CTLCOLORDLG:
        return HandleDialogDarkColors(msg, wParam);
    case WM_DRAWITEM:
        if (DrawDarkDialogButton(reinterpret_cast<const DRAWITEMSTRUCT *>(lParam)))
            return TRUE;
        break;
    case WM_DESTROY:
        if (g_hwndFindDlg == hDlg)
            g_hwndFindDlg = nullptr;
        SetFocus(g_hwndEditor);
        break;
    }
    return FALSE;
}

static void OpenFindDialog(int templateId)
{
    if (g_hwndFindDlg)
    {
        SetFocus(g_hwndFindDlg);
        return;
    }
    g_hwndFindDlg = CreateDialogParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(templateId), g_hwndMain, FindDlgProc, 0);
    if (g_hwndFindDlg)
        ShowWindow(g_hwndFindDlg, SW_SHOW);
}

void EditFind()
{
    OpenFindDialog(IDD_FIND);
}

void EditFindNext()
{
    if (!g_state.findText.empty())
        DoFind(true);
}

void EditFindPrev()
{
    if (!g_state.findText.empty())
        DoFind(false);
}

void EditReplace()
{
    OpenFindDialog(IDD_REPLACE);
}

INT_PTR CALLBACK GotoDlgProc(HWND hDlg, UINT msg, WPARAM wParam, LPARAM lParam)
{
    switch (msg)
    {
    case WM_INITDIALOG:
    {
        const auto &lang = GetLangStrings();
        SetWindowTextW(hDlg, lang.dialogGoTo.c_str());
        SetDlgItemTextW(hDlg, IDC_DLG_VALUE_LABEL, lang.dialogLineNumber.c_str());
        SetDlgItemTextW(hDlg, IDOK, lang.dialogOK.c_str());
        SetDlgItemTextW(hDlg, IDCANCEL, lang.dialogCancel.c_str());
        DWORD start = 0;
        SendMessageW(g_hwndEditor, EM_GETSEL, reinterpret_cast<WPARAM>(&start), 0);
        const LRESULT curLine = SendMessageW(g_hwndEditor, EM_EXLINEFROMCHAR, 0, start) + 1;
        SetDlgItemInt(hDlg, IDC_DLG_VALUE, static_cast<UINT>(curLine), FALSE);
        ApplyDialogDarkMode(hDlg);
        return TRUE;
    }
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLORBTN:
    case WM_CTLCOLORDLG:
        return HandleDialogDarkColors(msg, wParam);
    case WM_DRAWITEM:
        if (DrawDarkDialogButton(reinterpret_cast<const DRAWITEMSTRUCT *>(lParam)))
            return TRUE;
        break;
    case WM_COMMAND:
        if (LOWORD(wParam) == IDOK)
        {
            const int line = static_cast<int>(GetDlgItemInt(hDlg, IDC_DLG_VALUE, nullptr, FALSE));
            if (line > 0)
            {
                LRESULT charIndex = SendMessageW(g_hwndEditor, EM_LINEINDEX, static_cast<WPARAM>(line) - 1, 0);
                if (charIndex != -1)
                {
                    SendMessageW(g_hwndEditor, EM_SETSEL, charIndex, charIndex);
                    SendMessageW(g_hwndEditor, EM_SCROLLCARET, 0, 0);
                    DestroyWindow(hDlg);
                }
                else
                {
                    const auto &lang = GetLangStrings();
                    MessageBoxW(hDlg, lang.msgLineBeyondTotal.c_str(), FormatLang(lang.dialogTitleFormat, {lang.appName, lang.dialogGoTo}).c_str(), MB_OK | MB_ICONWARNING);
                }
            }
            return TRUE;
        }
        else if (LOWORD(wParam) == IDCANCEL)
        {
            DestroyWindow(hDlg);
            return TRUE;
        }
        break;
    case WM_DESTROY:
        if (g_hwndGotoDlg == hDlg)
            g_hwndGotoDlg = nullptr;
        SetFocus(g_hwndEditor);
        break;
    }
    return FALSE;
}

void EditGoto()
{
    if (g_hwndGotoDlg)
    {
        SetFocus(g_hwndGotoDlg);
        return;
    }
    g_hwndGotoDlg = CreateDialogParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDD_GOTO), g_hwndMain, GotoDlgProc, 0);
    if (g_hwndGotoDlg)
        ShowWindow(g_hwndGotoDlg, SW_SHOW);
}

void FormatFont()
{
    // Start from the saved base font at the editor's DPI. g_state.hFont is scaled by the zoom level,
    // so it would show (and save) the wrong size at any zoom other than 100%.
    const int dpi = static_cast<int>(g_state.dpi);
    LOGFONTW lf{};
    lf.lfHeight = -MulDiv(g_state.fontSize, dpi, 72);
    wcsncpy_s(lf.lfFaceName, LF_FACESIZE, g_state.fontName.c_str(), _TRUNCATE);
    lf.lfWeight = g_state.fontWeight;
    lf.lfItalic = g_state.fontItalic ? TRUE : FALSE;
    lf.lfUnderline = g_state.fontUnderline ? TRUE : FALSE;
    lf.lfCharSet = DEFAULT_CHARSET;
    lf.lfOutPrecision = OUT_DEFAULT_PRECIS;
    lf.lfClipPrecision = CLIP_DEFAULT_PRECIS;
    lf.lfQuality = CLEARTYPE_QUALITY;
    lf.lfPitchAndFamily = DEFAULT_PITCH | FF_DONTCARE;
    CHOOSEFONTW cf{};
    cf.lStructSize = sizeof(cf);
    cf.hwndOwner = g_hwndMain;
    cf.lpLogFont = &lf;
    cf.Flags = CF_SCREENFONTS | CF_INITTOLOGFONTSTRUCT | CF_FORCEFONTEXIST | CF_BOTH;
    if (ChooseFontW(&cf))
    {
        g_state.fontName = lf.lfFaceName;
        g_state.fontWeight = lf.lfWeight;
        g_state.fontItalic = (lf.lfItalic != 0);
        g_state.fontUnderline = (lf.lfUnderline != 0);
        const int height = (lf.lfHeight < 0) ? -lf.lfHeight : lf.lfHeight;
        const int size = MulDiv(height, 72, dpi);
        if (size > 0)
            g_state.fontSize = size;
        ApplyFont();
        SaveSettings(SettingFont);
    }
}

void ViewTransparency()
{
    DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDD_TRANSPARENCY), g_hwndMain, TransparencyDlgProc, 0);
    SetFocus(g_hwndEditor);
}

void HelpAbout()
{
    const auto &lang = GetLangStrings();
    MessageBoxW(g_hwndMain, lang.msgAbout.c_str(), lang.appName.c_str(), MB_ICONINFORMATION);
}
