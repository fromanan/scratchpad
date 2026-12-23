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

  File I/O operations with multi-encoding support (UTF-8, UTF-16, ANSI).
  Handles BOM detection, line ending conversion, and recent files tracking.
*/

#include "file.h"
#include "core/encoding.h"
#include "recovery.h"
#include "core/globals.h"
#include "lang/lang.h"
#include "editor.h"
#include "ui.h"
#include "resource.h"
#include "settings.h"
#include <shlwapi.h>
#include <algorithm>

const wchar_t *GetEncodingName(Encoding e)
{
    const auto &lang = GetLangStrings();
    switch (e)
    {
    case Encoding::UTF8:
        return lang.encodingUTF8.c_str();
    case Encoding::UTF8BOM:
        return lang.encodingUTF8BOM.c_str();
    case Encoding::UTF16LE:
        return lang.encodingUTF16LE.c_str();
    case Encoding::UTF16BE:
        return lang.encodingUTF16BE.c_str();
    case Encoding::ANSI:
        return lang.encodingANSI.c_str();
    }
    return L"";
}

const wchar_t *GetLineEndingName(LineEnding le)
{
    const auto &lang = GetLangStrings();
    switch (le)
    {
    case LineEnding::CRLF:
        return lang.lineEndingCRLF.c_str();
    case LineEnding::LF:
        return lang.lineEndingLF.c_str();
    case LineEnding::CR:
        return lang.lineEndingCR.c_str();
    }
    return L"";
}

void LoadFile(const std::wstring &path)
{
    const auto &lang = GetLangStrings();
    HANDLE hFile = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                               OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hFile == INVALID_HANDLE_VALUE)
    {
        MessageBoxW(g_hwndMain, lang.msgCannotOpenFile.c_str(), lang.msgError.c_str(), MB_ICONERROR);
        return;
    }
    LARGE_INTEGER size{};
    if (!GetFileSizeEx(hFile, &size) || size.QuadPart > INT_MAX)
    {
        CloseHandle(hFile);
        MessageBoxW(g_hwndMain, lang.msgCannotOpenFile.c_str(), lang.msgError.c_str(), MB_ICONERROR);
        return;
    }
    std::vector<BYTE> data(static_cast<size_t>(size.QuadPart));
    DWORD read = 0;
    const bool loaded = data.empty() ||
                        (ReadFile(hFile, data.data(), static_cast<DWORD>(data.size()), &read, nullptr) &&
                         read == data.size());
    CloseHandle(hFile);
    if (!loaded)
    {
        MessageBoxW(g_hwndMain, lang.msgCannotOpenFile.c_str(), lang.msgError.c_str(), MB_ICONERROR);
        return;
    }
    auto [enc, le] = DetectEncoding(data);
    std::wstring text = DecodeText(data, enc);
    if (!DiscardRecovery())
        return;
    SetEditorText(text);
    g_state.filePath = path;
    g_state.recovered = false;
    g_state.encoding = enc;
    g_state.lineEnding = le;
    g_state.modified = false;
    UpdateTitle();
    UpdateStatus();
    AddRecentFile(g_state.filePath);
}

static bool WriteToHandle(HANDLE hFile, const std::vector<BYTE> &data)
{
    DWORD written = 0;
    return (data.empty() ||
            (WriteFile(hFile, data.data(), static_cast<DWORD>(data.size()), &written, nullptr) &&
             written == data.size())) &&
           FlushFileBuffers(hFile);
}

static bool WriteInPlace(const std::wstring &path, const std::vector<BYTE> &data)
{
    HANDLE hFile = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hFile == INVALID_HANDLE_VALUE)
        return false;
    const bool ok = WriteToHandle(hFile, data);
    CloseHandle(hFile);
    return ok;
}

// Writes the new contents to a temporary file next to the target and swaps it in, so a failed
// write never leaves the original truncated. Links and reparse points are written in place, since
// replacing them would break the link. If the folder does not allow creating files, or the swap is
// not supported, falls back to writing in place.
static bool WriteFileSafely(const std::wstring &path, const std::vector<BYTE> &data)
{
    bool exists = false;
    HANDLE existing = CreateFileW(path.c_str(), FILE_READ_ATTRIBUTES,
                                  FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                  OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (existing != INVALID_HANDLE_VALUE)
    {
        exists = true;
        BY_HANDLE_FILE_INFORMATION info{};
        const bool linked = GetFileInformationByHandle(existing, &info) &&
                            ((info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) || info.nNumberOfLinks > 1);
        CloseHandle(existing);
        if (linked)
            return WriteInPlace(path, data);
    }

    const std::wstring temporary = path + L".scratchpad-save.tmp";
    HANDLE hTemp = CreateFileW(temporary.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hTemp == INVALID_HANDLE_VALUE)
        return WriteInPlace(path, data);
    const bool written = WriteToHandle(hTemp, data);
    CloseHandle(hTemp);
    if (!written)
    {
        DeleteFileW(temporary.c_str());
        return false;
    }

    const bool swapped = exists
                             ? ReplaceFileW(path.c_str(), temporary.c_str(), nullptr, REPLACEFILE_IGNORE_MERGE_ERRORS, nullptr, nullptr)
                             : MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_WRITE_THROUGH);
    if (swapped)
        return true;
    DeleteFileW(temporary.c_str());
    return WriteInPlace(path, data);
}

bool SaveToPath(const std::wstring &path)
{
    const auto &lang = GetLangStrings();
    std::wstring text = GetEditorText();
    if (g_state.encoding == Encoding::ANSI && !FitsAnsiCodePage(text))
    {
        const int choice = MessageBoxW(g_hwndMain, lang.msgAnsiDataLoss.c_str(), lang.appName.c_str(),
                                       MB_YESNOCANCEL | MB_ICONWARNING);
        if (choice == IDCANCEL)
            return false;
        if (choice == IDYES)
        {
            g_state.encoding = Encoding::UTF8;
            UpdateStatus();
        }
    }
    std::vector<BYTE> data = EncodeText(text, g_state.encoding, g_state.lineEnding);
    if (!data.empty() && data.size() > MAXDWORD)
    {
        MessageBoxW(g_hwndMain, lang.msgCannotSaveFile.c_str(), lang.msgError.c_str(), MB_ICONERROR);
        return false;
    }
    if (!WriteFileSafely(path, data))
    {
        MessageBoxW(g_hwndMain, lang.msgCannotSaveFile.c_str(), lang.msgError.c_str(), MB_ICONERROR);
        return false;
    }
    g_state.filePath = path;
    g_state.recovered = false;
    g_state.modified = false;
    RetireRecovery();
    UpdateTitle();
    AddRecentFile(path);
    return true;
}

void AddRecentFile(const std::wstring &path)
{
    // Start from the saved list so files opened in other windows are kept.
    LoadSettings(SettingRecentFiles);
    auto it = std::find(g_state.recentFiles.begin(), g_state.recentFiles.end(), path);
    if (it != g_state.recentFiles.end())
        g_state.recentFiles.erase(it);
    g_state.recentFiles.push_front(path);
    while (g_state.recentFiles.size() > MAX_RECENT_FILES)
        g_state.recentFiles.pop_back();
    SaveSettings(SettingRecentFiles);
    UpdateRecentFilesMenu();
}

void UpdateRecentFilesMenu()
{
    HMENU hMenu = GetMenu(g_hwndMain);
    HMENU hFileMenu = GetSubMenu(hMenu, 0);
    static HMENU hRecentMenu = nullptr;
    if (hRecentMenu)
    {
        int count = GetMenuItemCount(hFileMenu);
        for (int i = 0; i < count; ++i)
        {
            if (GetSubMenu(hFileMenu, i) == hRecentMenu)
            {
                RemoveMenu(hFileMenu, static_cast<UINT>(i), MF_BYPOSITION);
                break;
            }
        }
        DestroyMenu(hRecentMenu);
        hRecentMenu = nullptr;
    }
    if (g_state.recentFiles.empty())
        return;
    const auto &lang = GetLangStrings();
    hRecentMenu = CreatePopupMenu();
    int id = IDM_FILE_RECENT_BASE;
    for (const auto &file : g_state.recentFiles)
    {
        std::wstring display = PathFindFileNameW(file.c_str());
        AppendMenuW(hRecentMenu, MF_STRING, id++, display.c_str());
    }
    InsertMenuW(hFileMenu, 5, MF_BYPOSITION | MF_POPUP, reinterpret_cast<UINT_PTR>(hRecentMenu), lang.menuRecentFiles.c_str());
}
