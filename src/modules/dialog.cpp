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
#include <cwctype>

static HBRUSH GetDialogBackgroundBrush()
{
    static HBRUSH brush = CreateSolidBrush(RGB(32, 32, 32));
    return brush;
}

static HBRUSH GetDialogEditBrush()
{
    static HBRUSH brush = CreateSolidBrush(RGB(45, 45, 45));
    return brush;
}

static bool DrawDarkDialogButton(const DRAWITEMSTRUCT *dis)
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

static void MakeDialogButtonsOwnerDraw(HWND hDlg)
{
    if (!IsDarkMode())
        return;
    wchar_t cls[16] = {};
    for (HWND h = GetWindow(hDlg, GW_CHILD); h; h = GetWindow(h, GW_HWNDNEXT))
    {
        if (GetClassNameW(h, cls, 16) > 0 && lstrcmpiW(cls, L"Button") == 0)
        {
            LONG_PTR style = GetWindowLongPtrW(h, GWL_STYLE);
            SetWindowLongPtrW(h, GWL_STYLE, (style & ~BS_TYPEMASK) | BS_OWNERDRAW);
            InvalidateRect(h, nullptr, TRUE);
        }
    }
}

static void ApplyDialogDarkMode(HWND hDlg)
{
    if (!IsDarkMode())
        return;
    SetTitleBarDark(hDlg, TRUE);
    SetWindowTheme(hDlg, L"DarkMode_Explorer", nullptr);
    for (HWND h = GetWindow(hDlg, GW_CHILD); h; h = GetWindow(h, GW_HWNDNEXT))
        SetWindowTheme(h, L"DarkMode_Explorer", nullptr);
    MakeDialogButtonsOwnerDraw(hDlg);
}

static INT_PTR HandleDialogDarkColors(UINT msg, WPARAM wParam)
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

void DoFind(bool forward)
{
    if (g_state.findText.empty())
        return;
    std::wstring text = GetEditorText();
    DWORD start = 0, end = 0;
    SendMessageW(g_hwndEditor, EM_GETSEL, reinterpret_cast<WPARAM>(&start), reinterpret_cast<LPARAM>(&end));
    std::wstring textLower = text;
    std::transform(textLower.begin(), textLower.end(), textLower.begin(), towlower);
    std::wstring findLower = g_state.findText;
    std::transform(findLower.begin(), findLower.end(), findLower.begin(), towlower);
    size_t pos = std::wstring::npos;
    if (forward)
    {
        pos = textLower.find(findLower, end);
        if (pos == std::wstring::npos)
            pos = textLower.find(findLower);
    }
    else
    {
        if (start > 0)
            pos = textLower.rfind(findLower, start - 1);
        if (pos == std::wstring::npos)
            pos = textLower.rfind(findLower);
    }
    if (pos != std::wstring::npos)
    {
        SendMessageW(g_hwndEditor, EM_SETSEL, pos, pos + g_state.findText.size());
        SendMessageW(g_hwndEditor, EM_SCROLLCARET, 0, 0);
    }
    else
    {
        const auto &lang = GetLangStrings();
        MessageBoxW(g_hwndMain, (lang.msgCannotFind + g_state.findText + L"\"").c_str(), lang.appName.c_str(), MB_ICONINFORMATION);
    }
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
        if (replace)
        {
            SetDlgItemTextW(hDlg, IDC_DLG_REPLACE_LABEL, lang.dialogReplaceLabel.c_str());
            SetDlgItemTextW(hDlg, IDC_DLG_REPLACE_TEXT, g_state.replaceText.c_str());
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
        case IDC_DLG_REPLACE:
        {
            g_state.findText = GetDlgItemString(hDlg, IDC_DLG_FIND_TEXT);
            g_state.replaceText = GetDlgItemString(hDlg, IDC_DLG_REPLACE_TEXT);
            if (g_state.findText.empty())
                return TRUE;
            DWORD start = 0, end = 0;
            SendMessageW(g_hwndEditor, EM_GETSEL, reinterpret_cast<WPARAM>(&start), reinterpret_cast<LPARAM>(&end));
            if (start != end)
            {
                std::wstring text = GetEditorText();
                std::wstring sel = text.substr(start, end - start);
                std::transform(sel.begin(), sel.end(), sel.begin(), towlower);
                std::wstring findLower = g_state.findText;
                std::transform(findLower.begin(), findLower.end(), findLower.begin(), towlower);
                if (sel == findLower)
                    SendMessageW(g_hwndEditor, EM_REPLACESEL, TRUE, reinterpret_cast<LPARAM>(g_state.replaceText.c_str()));
            }
            DoFind(true);
            return TRUE;
        }
        case IDC_DLG_REPLACE_ALL:
        {
            g_state.findText = GetDlgItemString(hDlg, IDC_DLG_FIND_TEXT);
            g_state.replaceText = GetDlgItemString(hDlg, IDC_DLG_REPLACE_TEXT);
            if (g_state.findText.empty())
                return TRUE;
            std::wstring text = GetEditorText();
            std::wstring findLower = g_state.findText;
            std::transform(findLower.begin(), findLower.end(), findLower.begin(), towlower);
            std::wstring lower = text;
            std::transform(lower.begin(), lower.end(), lower.begin(), towlower);
            std::wstring newText;
            size_t lastPos = 0, pos = 0;
            while ((pos = lower.find(findLower, lastPos)) != std::wstring::npos)
            {
                newText += text.substr(lastPos, pos - lastPos);
                newText += g_state.replaceText;
                lastPos = pos + g_state.findText.size();
            }
            newText += text.substr(lastPos);
            if (newText != text)
            {
                // Replace the whole document as one selection edit so a single Undo restores it.
                DWORD selStart = 0;
                SendMessageW(g_hwndEditor, EM_GETSEL, reinterpret_cast<WPARAM>(&selStart), 0);
                SendMessageW(g_hwndEditor, EM_SETSEL, 0, -1);
                SendMessageW(g_hwndEditor, EM_REPLACESEL, TRUE, reinterpret_cast<LPARAM>(newText.c_str()));
                const DWORD caret = (std::min)(selStart, static_cast<DWORD>(newText.size()));
                SendMessageW(g_hwndEditor, EM_SETSEL, caret, caret);
                SendMessageW(g_hwndEditor, EM_SCROLLCARET, 0, 0);
            }
            return TRUE;
        }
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
                    MessageBoxW(hDlg, L"The line number is beyond the total number of lines.", (lang.appName + L" - " + lang.dialogGoTo).c_str(), MB_OK | MB_ICONWARNING);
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
    LOGFONTW lf{};
    if (g_state.hFont)
        GetObjectW(g_state.hFont, sizeof(LOGFONTW), &lf);
    else
    {
        HDC hdc = GetDC(g_hwndMain);
        lf.lfHeight = -MulDiv(g_state.fontSize, GetDeviceCaps(hdc, LOGPIXELSY), 72);
        ReleaseDC(g_hwndMain, hdc);
        wcscpy_s(lf.lfFaceName, g_state.fontName.c_str());
        lf.lfWeight = g_state.fontWeight;
        lf.lfItalic = g_state.fontItalic ? TRUE : FALSE;
        lf.lfUnderline = g_state.fontUnderline ? TRUE : FALSE;
        lf.lfCharSet = DEFAULT_CHARSET;
        lf.lfOutPrecision = OUT_DEFAULT_PRECIS;
        lf.lfClipPrecision = CLIP_DEFAULT_PRECIS;
        lf.lfQuality = CLEARTYPE_QUALITY;
        lf.lfPitchAndFamily = DEFAULT_PITCH | FF_DONTCARE;
    }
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
        HDC hdc2 = GetDC(g_hwndMain);
        g_state.fontSize = MulDiv(-lf.lfHeight, 72, GetDeviceCaps(hdc2, LOGPIXELSY));
        ReleaseDC(g_hwndMain, hdc2);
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
