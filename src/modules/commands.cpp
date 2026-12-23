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

#include "commands.h"
#include "core/globals.h"
#include "editor.h"
#include "file.h"
#include "recovery.h"
#include "ui.h"
#include "settings.h"
#include "resource.h"
#include "lang/lang.h"
#include <commdlg.h>
#include <richedit.h>
#include <shlwapi.h>
#include <shellapi.h>
#include <algorithm>
#include <vector>

// Characters for a path from the Open and Save As dialogs: the longest path Windows supports.
static const size_t LONG_PATH_BUFFER = 32768;

HICON LoadCustomIcon(const wchar_t *path)
{
    HICON icon = static_cast<HICON>(LoadImageW(nullptr, path, IMAGE_ICON, 0, 0, LR_LOADFROMFILE | LR_DEFAULTSIZE));
    if (icon)
        return icon;

    HICON largeIcon = nullptr;
    HICON smallIcon = nullptr;
    if (ExtractIconExW(path, 0, &largeIcon, &smallIcon, 1) == 0)
        return nullptr;

    if (largeIcon)
    {
        if (smallIcon)
            DestroyIcon(smallIcon);
        return largeIcon;
    }
    return smallIcon;
}

bool ConfirmDiscard()
{
    if (!g_state.modified || (g_state.filePath.empty() && GetEditorText().empty()))
        return true;

    const auto &lang = GetLangStrings();
    std::wstring filename = g_state.filePath.empty() ? lang.untitled : PathFindFileNameW(g_state.filePath.c_str());
    const std::wstring msg = FormatLang(lang.msgSaveChangesFormat, {filename});
    int result = MessageBoxW(g_hwndMain, msg.c_str(), lang.appName.c_str(), MB_YESNOCANCEL | MB_ICONWARNING);
    if (result == IDYES)
        return FileSave();
    return result == IDNO;
}

void FileNew()
{
    if (!ConfirmDiscard() || !DiscardRecovery())
        return;
    SetEditorText(L"");
    g_state.filePath.clear();
    g_state.recovered = false;
    g_state.modified = false;
    g_state.encoding = Encoding::UTF8;
    g_state.lineEnding = LineEnding::CRLF;
    UpdateTitle();
    UpdateStatus();
}

void FileOpen()
{
    if (!ConfirmDiscard())
        return;
    std::vector<wchar_t> path(LONG_PATH_BUFFER, L'\0');
    OPENFILENAMEW ofn = {};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = g_hwndMain;
    ofn.lpstrFilter = GetLangStrings().filterText.c_str();
    ofn.lpstrFile = path.data();
    ofn.nMaxFile = static_cast<DWORD>(path.size());
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_HIDEREADONLY | OFN_ENABLESIZING;
    if (GetOpenFileNameW(&ofn))
        LoadFile(path.data());
}

bool FileSave()
{
    if (g_state.filePath.empty() || g_state.recovered)
        return FileSaveAs();
    return SaveToPath(g_state.filePath);
}

bool FileSaveAs()
{
    std::vector<wchar_t> path(LONG_PATH_BUFFER, L'\0');
    if (g_state.recovered && g_state.filePath.size() < path.size())
        std::copy(g_state.filePath.begin(), g_state.filePath.end(), path.begin());
    OPENFILENAMEW ofn = {};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = g_hwndMain;
    ofn.lpstrFilter = GetLangStrings().filterText.c_str();
    ofn.lpstrFile = path.data();
    ofn.nMaxFile = static_cast<DWORD>(path.size());
    ofn.lpstrDefExt = L"txt";
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_ENABLESIZING;
    return GetSaveFileNameW(&ofn) && SaveToPath(path.data());
}

// Printed text is measured and drawn without tab handling, so tabs become spaces up to the next
// stop, every PRINT_TAB_WIDTH characters.
static const size_t PRINT_TAB_WIDTH = 8;

static std::wstring ExpandTabsForPrint(const std::wstring &line)
{
    if (line.find(L'\t') == std::wstring::npos)
        return line;
    std::wstring result;
    result.reserve(line.size() + PRINT_TAB_WIDTH);
    for (wchar_t c : line)
    {
        if (c == L'\t')
            result.append(PRINT_TAB_WIDTH - result.size() % PRINT_TAB_WIDTH, L' ');
        else
            result += c;
    }
    return result;
}

// Splits one line of text into printed lines no wider than maxWidth, breaking at the last space
// that fits, or inside a word that is wider than a whole line.
static void WrapLineForPrint(HDC hDC, const std::wstring &line, int maxWidth, std::vector<std::wstring> &out)
{
    // More characters than fit on any printed line; keeps measuring a very long line linear.
    const size_t measureLimit = 4096;
    if (line.empty())
    {
        out.push_back(line);
        return;
    }
    size_t pos = 0;
    while (pos < line.size())
    {
        const size_t remaining = line.size() - pos;
        const int measured = static_cast<int>((std::min)(remaining, measureLimit));
        int fit = 0;
        SIZE extent = {};
        if (!GetTextExtentExPointW(hDC, line.c_str() + pos, measured, maxWidth, &fit, nullptr, &extent))
            fit = measured;
        if (static_cast<size_t>(fit) >= remaining)
        {
            out.push_back(line.substr(pos));
            return;
        }
        // The character just past the ones that fit may itself be the space to break at.
        size_t end = pos + static_cast<size_t>(fit);
        size_t breakAt = end;
        while (breakAt > pos && line[breakAt] != L' ')
            --breakAt;
        if (breakAt > pos)
            end = breakAt;
        else
        {
            end = pos + static_cast<size_t>((std::max)(fit, 1));
            if (IS_HIGH_SURROGATE(line[end - 1]))
            {
                if (end - pos > 1)
                    --end;
                else if (end < line.size())
                    ++end;
            }
        }
        size_t pieceEnd = end;
        while (pieceEnd > pos && line[pieceEnd - 1] == L' ')
            --pieceEnd;
        out.push_back(line.substr(pos, pieceEnd - pos));
        pos = end;
        while (pos < line.size() && line[pos] == L' ')
            ++pos;
    }
}

// Page Setup margins, in hundredths of a millimetre from the edges of the paper: 20 mm at the
// sides and 25 mm at the top and bottom until the user picks others.
static constexpr RECT DEFAULT_PAGE_MARGINS = {2000, 2500, 2000, 2500};

// g_pageSetup is set up the first time Page Setup or Print needs it.
static void InitPageSetup()
{
    if (g_pageSetup.lStructSize != 0)
        return;
    g_pageSetup.lStructSize = sizeof(g_pageSetup);
    g_pageSetup.rtMargin = DEFAULT_PAGE_MARGINS;
}

// g_pageSetup owns the printer and paper choice (hDevMode and hDevNames) shared by Page Setup
// and Print. Each dialog gets the handles, may free or reallocate them itself and returns the
// ones to keep, so the caller stores what it returns and frees nothing. They are only freed
// here, when the saved printer no longer exists, and otherwise live until the process exits.
static void ForgetSavedPrinter()
{
    if (g_pageSetup.hDevMode)
        GlobalFree(g_pageSetup.hDevMode);
    if (g_pageSetup.hDevNames)
        GlobalFree(g_pageSetup.hDevNames);
    g_pageSetup.hDevMode = nullptr;
    g_pageSetup.hDevNames = nullptr;
}

static bool HasSavedPrinter() { return g_pageSetup.hDevMode || g_pageSetup.hDevNames; }

// The dialogs fail with these when the saved printer was removed or renamed.
static bool IsSavedPrinterError(DWORD error)
{
    return error == PDERR_PRINTERNOTFOUND || error == PDERR_DNDMMISMATCH;
}

void FilePrint()
{
    std::wstring text = GetEditorText();
    InitPageSetup();
    PRINTDLGW pd = {};
    pd.lStructSize = sizeof(pd);
    pd.hwndOwner = g_hwndMain;
    pd.Flags = PD_RETURNDC | PD_NOPAGENUMS | PD_NOSELECTION;
    pd.hDevMode = g_pageSetup.hDevMode;
    pd.hDevNames = g_pageSetup.hDevNames;
    BOOL chosen = PrintDlgW(&pd);
    if (!chosen && HasSavedPrinter() && IsSavedPrinterError(CommDlgExtendedError()))
    {
        // Fall back to the default printer, as before Page Setup was used.
        ForgetSavedPrinter();
        pd.hDevMode = nullptr;
        pd.hDevNames = nullptr;
        chosen = PrintDlgW(&pd);
    }
    // Keep what the dialog returned, even when cancelled: the handles passed in may have been
    // replaced, and the ones returned (the same ones if nothing changed) are now the shared ones.
    g_pageSetup.hDevMode = pd.hDevMode;
    g_pageSetup.hDevNames = pd.hDevNames;
    if (!chosen)
        return;
    HDC hDC = pd.hDC;
    if (!hDC)
        return;
    DOCINFOW di = {};
    di.cbSize = sizeof(di);
    const auto &lang = GetLangStrings();
    std::wstring docName = g_state.filePath.empty() ? lang.untitled : PathFindFileNameW(g_state.filePath.c_str());
    di.lpszDocName = docName.c_str();

    // Page Setup margins are in hundredths of a millimetre from the edges of the paper, while
    // device coordinates start at the printable area.
    const RECT margins = g_pageSetup.rtMargin;
    const int dpiX = GetDeviceCaps(hDC, LOGPIXELSX);
    const int dpiY = GetDeviceCaps(hDC, LOGPIXELSY);
    const int printableWidth = GetDeviceCaps(hDC, HORZRES);
    const int printableHeight = GetDeviceCaps(hDC, VERTRES);
    const int offsetX = GetDeviceCaps(hDC, PHYSICALOFFSETX);
    const int offsetY = GetDeviceCaps(hDC, PHYSICALOFFSETY);
    const int paperWidth = GetDeviceCaps(hDC, PHYSICALWIDTH);
    const int paperHeight = GetDeviceCaps(hDC, PHYSICALHEIGHT);
    RECT area;
    area.left = (std::max)(0, MulDiv(margins.left, dpiX, 2540) - offsetX);
    area.top = (std::max)(0, MulDiv(margins.top, dpiY, 2540) - offsetY);
    area.right = (std::min)(printableWidth, paperWidth - MulDiv(margins.right, dpiX, 2540) - offsetX);
    area.bottom = (std::min)(printableHeight, paperHeight - MulDiv(margins.bottom, dpiY, 2540) - offsetY);
    if (area.right <= area.left || area.bottom <= area.top)
        area = {0, 0, printableWidth, printableHeight};

    // The editor's font at its own size; the zoom level only affects the screen.
    HFONT hPrintFont = CreateFontW(-MulDiv(g_state.fontSize, dpiY, 72), 0, 0, 0, g_state.fontWeight,
                                   g_state.fontItalic, g_state.fontUnderline, FALSE, DEFAULT_CHARSET,
                                   OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, PROOF_QUALITY,
                                   DEFAULT_PITCH | FF_DONTCARE, g_state.fontName.c_str());
    HGDIOBJ hOldFont = hPrintFont ? SelectObject(hDC, hPrintFont) : nullptr;
    TEXTMETRICW tm = {};
    GetTextMetricsW(hDC, &tm);
    const int lineHeight = (std::max)(1, static_cast<int>(tm.tmHeight + tm.tmExternalLeading));
    const int linesPerPage = (std::max)(1, static_cast<int>((area.bottom - area.top) / lineHeight));
    const int printWidth = area.right - area.left;

    std::vector<std::wstring> printed;
    std::wstring line;
    for (size_t i = 0; i <= text.size(); ++i)
    {
        if (i == text.size() || text[i] == L'\n' || text[i] == L'\r')
        {
            WrapLineForPrint(hDC, ExpandTabsForPrint(line), printWidth, printed);
            line.clear();
            if (i < text.size() && text[i] == L'\r' && i + 1 < text.size() && text[i + 1] == L'\n')
                ++i;
        }
        else
            line += text[i];
    }

    const bool started = StartDocW(hDC, &di) > 0;
    // Cancelling the file name prompt of a print-to-file printer is not an error.
    const bool cancelled = !started && GetLastError() == ERROR_CANCELLED;
    bool ok = started;
    if (started)
    {
        size_t index = 0;
        do
        {
            if (StartPage(hDC) <= 0)
            {
                ok = false;
                break;
            }
            if (hPrintFont)
                SelectObject(hDC, hPrintFont);
            int y = area.top;
            for (int i = 0; i < linesPerPage && index < printed.size(); ++i, ++index)
            {
                const std::wstring &piece = printed[index];
                TextOutW(hDC, area.left, y, piece.c_str(), static_cast<int>(piece.size()));
                y += lineHeight;
            }
            if (EndPage(hDC) <= 0)
            {
                ok = false;
                break;
            }
        } while (index < printed.size());
        if (ok)
            ok = EndDoc(hDC) > 0;
        else
            AbortDoc(hDC);
    }
    if (hOldFont)
        SelectObject(hDC, hOldFont);
    if (hPrintFont)
        DeleteObject(hPrintFont);
    DeleteDC(hDC);
    if (!ok && !cancelled)
        MessageBoxW(g_hwndMain, lang.msgCannotPrint.c_str(), lang.msgError.c_str(), MB_ICONERROR);
}

void FilePageSetup()
{
    InitPageSetup();
    g_pageSetup.hwndOwner = g_hwndMain;
    g_pageSetup.Flags = PSD_MARGINS | PSD_INHUNDREDTHSOFMILLIMETERS;
    // The dialog updates g_pageSetup's handles in place, so it keeps owning them.
    if (!PageSetupDlgW(&g_pageSetup) && HasSavedPrinter() && IsSavedPrinterError(CommDlgExtendedError()))
    {
        ForgetSavedPrinter();
        PageSetupDlgW(&g_pageSetup);
    }
}

void EditUndo() { SendMessageW(g_hwndEditor, EM_UNDO, 0, 0); }
void EditRedo() { SendMessageW(g_hwndEditor, EM_REDO, 0, 0); }
void EditCut() { SendMessageW(g_hwndEditor, WM_CUT, 0, 0); }
void EditCopy() { SendMessageW(g_hwndEditor, WM_COPY, 0, 0); }
void EditPaste() { SendMessageW(g_hwndEditor, WM_PASTE, 0, 0); }
void EditDelete() { SendMessageW(g_hwndEditor, WM_CLEAR, 0, 0); }
void EditSelectAll() { SendMessageW(g_hwndEditor, EM_SETSEL, 0, -1); }

void EditTimeDate()
{
    // Like Windows Notepad: the user's short time (without seconds), a space, the user's short date.
    SYSTEMTIME st;
    GetLocalTime(&st);
    wchar_t time[128] = {0};
    wchar_t date[128] = {0};
    if (!GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, TIME_NOSECONDS, &st, nullptr, time, ARRAYSIZE(time)))
        time[0] = L'\0';
    if (!GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, DATE_SHORTDATE, &st, nullptr, date, ARRAYSIZE(date), nullptr))
        date[0] = L'\0';
    std::wstring text = time;
    if (time[0] && date[0])
        text += L' ';
    text += date;
    SendMessageW(g_hwndEditor, EM_REPLACESEL, TRUE, reinterpret_cast<LPARAM>(text.c_str()));
}

void FormatWordWrap()
{
    g_state.wordWrap = !g_state.wordWrap;
    CheckMenuItem(GetMenu(g_hwndMain), IDM_FORMAT_WORDWRAP, g_state.wordWrap ? MF_CHECKED : MF_UNCHECKED);
    ApplyWordWrap();
    SaveSettings(SettingWordWrap);
}

void ViewZoomIn()
{
    static const int levels[] = {25, 50, 75, 100, 125, 150, 175, 200, 250, 300, 350, 400, 450, 500};
    for (int l : levels)
    {
        if (l > g_state.zoomLevel)
        {
            g_state.zoomLevel = l;
            ApplyZoom();
            UpdateStatus();
            SaveSettings(SettingZoom);
            return;
        }
    }
}

void ViewZoomOut()
{
    static const int levels[] = {25, 50, 75, 100, 125, 150, 175, 200, 250, 300, 350, 400, 450, 500};
    for (int i = 13; i >= 0; --i)
    {
        if (levels[i] < g_state.zoomLevel)
        {
            g_state.zoomLevel = levels[i];
            ApplyZoom();
            UpdateStatus();
            SaveSettings(SettingZoom);
            return;
        }
    }
}

void ViewZoomDefault()
{
    g_state.zoomLevel = ZOOM_DEFAULT;
    ApplyZoom();
    UpdateStatus();
    SaveSettings(SettingZoom);
}

void ViewStatusBar()
{
    g_state.showStatusBar = !g_state.showStatusBar;
    CheckMenuItem(GetMenu(g_hwndMain), IDM_VIEW_STATUSBAR, g_state.showStatusBar ? MF_CHECKED : MF_UNCHECKED);
    ResizeControls();
    UpdateStatus();
    SaveSettings(SettingStatusBar);
}

void ViewChangeIcon()
{
    const auto &lang = GetLangStrings();
    wchar_t path[MAX_PATH] = {0};
    OPENFILENAMEW ofn = {};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = g_hwndMain;
    ofn.lpstrFilter = lang.filterIcons.c_str();
    ofn.lpstrFile = path;
    ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_HIDEREADONLY;
    if (GetOpenFileNameW(&ofn))
    {
        HICON hNewIcon = LoadCustomIcon(path);
        if (hNewIcon)
        {
            if (g_hCustomIcon && g_hCustomIcon != hNewIcon)
                DestroyIcon(g_hCustomIcon);
            g_hCustomIcon = hNewIcon;
            g_state.customIconPath = path;
            SendMessageW(g_hwndMain, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(hNewIcon));
            SendMessageW(g_hwndMain, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(hNewIcon));
            SaveSettings(SettingCustomIcon);
        }
        else
            MessageBoxW(g_hwndMain, lang.msgCannotLoadIcon.c_str(), lang.appName.c_str(), MB_ICONERROR);
    }
}

void ViewResetIcon()
{
    if (g_hCustomIcon)
    {
        DestroyIcon(g_hCustomIcon);
        g_hCustomIcon = nullptr;
    }
    g_state.customIconPath.clear();
    HICON hDefaultIcon = LoadIconW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDI_NOTEPAD));
    SendMessageW(g_hwndMain, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(hDefaultIcon));
    SendMessageW(g_hwndMain, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(hDefaultIcon));
    SaveSettings(SettingCustomIcon);
}

void HelpCheckUpdates()
{
    ShellExecuteW(nullptr, L"open", L"https://github.com/fromanan/legacy-notepad/releases/latest", nullptr, nullptr, SW_SHOWNORMAL);
}

void ViewAlwaysOnTop()
{
    g_state.alwaysOnTop = !g_state.alwaysOnTop;
    CheckMenuItem(GetMenu(g_hwndMain), IDM_VIEW_ALWAYSONTOP, g_state.alwaysOnTop ? MF_CHECKED : MF_UNCHECKED);
    SetWindowPos(g_hwndMain, g_state.alwaysOnTop ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
    SaveSettings(SettingAlwaysOnTop);
}
