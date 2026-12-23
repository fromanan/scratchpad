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

  Background image rendering with GDI+ support and multiple positioning modes.
  Supports tile, stretch, fit, fill, and nine anchor point positions.
*/

#include "background.h"
#include "dialog.h"
#include "core/globals.h"
#include "theme.h"
#include "resource.h"
#include "lang/lang.h"
#include "settings.h"
#include <commdlg.h>
#include <algorithm>

void LoadBackgroundImage(const std::wstring &path)
{
    if (g_bgImage)
    {
        delete g_bgImage;
        g_bgImage = nullptr;
    }
    g_bgImage = Gdiplus::Image::FromFile(path.c_str());
    if (g_bgImage && g_bgImage->GetLastStatus() != Gdiplus::Ok)
    {
        delete g_bgImage;
        g_bgImage = nullptr;
    }
    g_state.background.imagePath = path;
    g_state.background.enabled = (g_bgImage != nullptr);
    InvalidateRect(g_hwndEditor, nullptr, TRUE);
}

void PaintBackground(HDC hdc, const RECT &rc)
{
    if (!g_state.background.enabled || !g_bgImage)
        return;
    Gdiplus::Graphics graphics(hdc);
    graphics.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
    int imgW = g_bgImage->GetWidth();
    int imgH = g_bgImage->GetHeight();
    int winW = rc.right - rc.left;
    int winH = rc.bottom - rc.top;
    Gdiplus::ImageAttributes imgAttr;
    float opacity = g_state.background.opacity / 255.0f;
    Gdiplus::ColorMatrix colorMatrix = {{
        {1.0f, 0.0f, 0.0f, 0.0f, 0.0f},
        {0.0f, 1.0f, 0.0f, 0.0f, 0.0f},
        {0.0f, 0.0f, 1.0f, 0.0f, 0.0f},
        {0.0f, 0.0f, 0.0f, opacity, 0.0f},
        {0.0f, 0.0f, 0.0f, 0.0f, 1.0f},
    }};
    imgAttr.SetColorMatrix(&colorMatrix, Gdiplus::ColorMatrixFlagsDefault, Gdiplus::ColorAdjustTypeBitmap);
    auto drawImage = [&](int x, int y, int w, int h)
    {
        graphics.DrawImage(g_bgImage, Gdiplus::Rect(x, y, w, h), 0, 0, imgW, imgH, Gdiplus::UnitPixel, &imgAttr);
    };
    switch (g_state.background.position)
    {
    case BgPosition::TopLeft:
        drawImage(0, 0, imgW, imgH);
        break;
    case BgPosition::TopCenter:
        drawImage((winW - imgW) / 2, 0, imgW, imgH);
        break;
    case BgPosition::TopRight:
        drawImage(winW - imgW, 0, imgW, imgH);
        break;
    case BgPosition::CenterLeft:
        drawImage(0, (winH - imgH) / 2, imgW, imgH);
        break;
    case BgPosition::Center:
        drawImage((winW - imgW) / 2, (winH - imgH) / 2, imgW, imgH);
        break;
    case BgPosition::CenterRight:
        drawImage(winW - imgW, (winH - imgH) / 2, imgW, imgH);
        break;
    case BgPosition::BottomLeft:
        drawImage(0, winH - imgH, imgW, imgH);
        break;
    case BgPosition::BottomCenter:
        drawImage((winW - imgW) / 2, winH - imgH, imgW, imgH);
        break;
    case BgPosition::BottomRight:
        drawImage(winW - imgW, winH - imgH, imgW, imgH);
        break;
    case BgPosition::Tile:
        for (int y = 0; y < winH; y += imgH)
            for (int x = 0; x < winW; x += imgW)
                drawImage(x, y, imgW, imgH);
        break;
    case BgPosition::Stretch:
        drawImage(0, 0, winW, winH);
        break;
    case BgPosition::Fit:
    {
        float scale = (std::min)(static_cast<float>(winW) / imgW, static_cast<float>(winH) / imgH);
        int newW = static_cast<int>(imgW * scale);
        int newH = static_cast<int>(imgH * scale);
        drawImage((winW - newW) / 2, (winH - newH) / 2, newW, newH);
        break;
    }
    case BgPosition::Fill:
    {
        float scale = (std::max)(static_cast<float>(winW) / imgW, static_cast<float>(winH) / imgH);
        int newW = static_cast<int>(imgW * scale);
        int newH = static_cast<int>(imgH * scale);
        drawImage((winW - newW) / 2, (winH - newH) / 2, newW, newH);
        break;
    }
    }
}

void UpdateBackgroundBitmap(HWND hwnd)
{
    if (!g_state.background.enabled || !g_bgImage)
    {
        if (g_bgBitmap)
        {
            DeleteObject(g_bgBitmap);
            g_bgBitmap = nullptr;
        }
        return;
    }
    RECT rc;
    GetClientRect(hwnd, &rc);
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    if (w <= 0 || h <= 0)
        return;
    if (g_bgBitmap && g_bgBitmapW == w && g_bgBitmapH == h)
        return;
    if (g_bgBitmap)
    {
        DeleteObject(g_bgBitmap);
        g_bgBitmap = nullptr;
    }
    HDC hdcScreen = GetDC(hwnd);
    HDC hdcMem = CreateCompatibleDC(hdcScreen);
    g_bgBitmap = CreateCompatibleBitmap(hdcScreen, w, h);
    g_bgBitmapW = w;
    g_bgBitmapH = h;
    HBITMAP hOldBmp = reinterpret_cast<HBITMAP>(SelectObject(hdcMem, g_bgBitmap));
    COLORREF bgColor = IsDarkMode() ? RGB(30, 30, 30) : GetSysColor(COLOR_WINDOW);
    HBRUSH hBrush = CreateSolidBrush(bgColor);
    FillRect(hdcMem, &rc, hBrush);
    DeleteObject(hBrush);
    PaintBackground(hdcMem, rc);
    SelectObject(hdcMem, hOldBmp);
    DeleteDC(hdcMem);
    ReleaseDC(hwnd, hdcScreen);
}

void SetBackgroundPosition(BgPosition pos)
{
    g_state.background.position = pos;
    HMENU hMenu = GetMenu(g_hwndMain);
    HMENU hViewMenu = GetSubMenu(hMenu, 3);
    HMENU hBgMenu = GetSubMenu(hViewMenu, 6);
    HMENU hPosMenu = GetSubMenu(hBgMenu, 4);
    for (int i = 0; i < 13; ++i)
        CheckMenuItem(hPosMenu, i, MF_BYPOSITION | MF_UNCHECKED);
    int idx = 0;
    switch (pos)
    {
    case BgPosition::TopLeft:
        idx = 0;
        break;
    case BgPosition::TopCenter:
        idx = 1;
        break;
    case BgPosition::TopRight:
        idx = 2;
        break;
    case BgPosition::CenterLeft:
        idx = 4;
        break;
    case BgPosition::Center:
        idx = 5;
        break;
    case BgPosition::CenterRight:
        idx = 6;
        break;
    case BgPosition::BottomLeft:
        idx = 8;
        break;
    case BgPosition::BottomCenter:
        idx = 9;
        break;
    case BgPosition::BottomRight:
        idx = 10;
        break;
    case BgPosition::Tile:
        idx = 12;
        break;
    case BgPosition::Stretch:
        idx = 13;
        break;
    case BgPosition::Fit:
        idx = 14;
        break;
    case BgPosition::Fill:
        idx = 15;
        break;
    }
    CheckMenuItem(hPosMenu, idx, MF_BYPOSITION | MF_CHECKED);
    SaveSettings(SettingBackgroundPosition);
    if (g_bgBitmap)
    {
        DeleteObject(g_bgBitmap);
        g_bgBitmap = nullptr;
    }
    InvalidateRect(g_hwndEditor, nullptr, TRUE);
}

void ViewSelectBackground()
{
    wchar_t path[MAX_PATH] = {0};
    OPENFILENAMEW ofn = {};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = g_hwndMain;
    ofn.lpstrFilter = L"Image Files (*.png;*.jpg;*.jpeg;*.bmp;*.gif)\0*.png;*.jpg;*.jpeg;*.bmp;*.gif\0All Files (*.*)\0*.*\0";
    ofn.lpstrFile = path;
    ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_HIDEREADONLY;
    if (GetOpenFileNameW(&ofn))
    {
        LoadBackgroundImage(path);
        SaveSettings(SettingBackgroundImage);
    }
}

void ViewClearBackground()
{
    if (g_bgImage)
    {
        delete g_bgImage;
        g_bgImage = nullptr;
    }
    if (g_bgBitmap)
    {
        DeleteObject(g_bgBitmap);
        g_bgBitmap = nullptr;
    }
    g_state.background.enabled = false;
    g_state.background.imagePath.clear();
    InvalidateRect(g_hwndEditor, nullptr, TRUE);
    SaveSettings(SettingBackgroundImage);
}

static INT_PTR CALLBACK OpacityDlgProc(HWND hDlg, UINT msg, WPARAM wParam, LPARAM lParam)
{
    switch (msg)
    {
    case WM_INITDIALOG:
    {
        const auto &lang = GetLangStrings();
        SetWindowTextW(hDlg, lang.dialogBgOpacity.c_str());
        SetDlgItemTextW(hDlg, IDC_DLG_VALUE_LABEL, lang.dialogBgOpacityLabel.c_str());
        SetDlgItemTextW(hDlg, IDOK, lang.dialogOK.c_str());
        SetDlgItemTextW(hDlg, IDCANCEL, lang.dialogCancel.c_str());
        SetDlgItemInt(hDlg, IDC_DLG_VALUE, g_state.background.opacity * 100 / 255, FALSE);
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
            int val = static_cast<int>(GetDlgItemInt(hDlg, IDC_DLG_VALUE, nullptr, FALSE));
            val = (val < 0) ? 0 : (val > 100) ? 100
                                              : val;
            g_state.background.opacity = static_cast<BYTE>(val * 255 / 100);
            SaveSettings(SettingBackgroundOpacity);
            EndDialog(hDlg, IDOK);
            return TRUE;
        }
        if (LOWORD(wParam) == IDCANCEL)
        {
            EndDialog(hDlg, IDCANCEL);
            return TRUE;
        }
        break;
    }
    return FALSE;
}

void ViewBackgroundOpacity()
{
    if (DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDD_BG_OPACITY), g_hwndMain,
                        OpacityDlgProc, 0) != IDOK)
    {
        SetFocus(g_hwndEditor);
        return;
    }
    if (g_bgBitmap)
    {
        DeleteObject(g_bgBitmap);
        g_bgBitmap = nullptr;
    }
    InvalidateRect(g_hwndEditor, nullptr, TRUE);
    SetFocus(g_hwndEditor);
}
