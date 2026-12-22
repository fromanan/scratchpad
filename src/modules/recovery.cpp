#include "recovery.h"

#include <shlobj.h>
#include <shlwapi.h>
#include <algorithm>
#include <chrono>
#include <future>
#include <vector>

#include "commands.h"
#include "core/globals.h"
#include "editor.h"
#include "resource.h"
#include "ui.h"

namespace
{
struct Header
{
    DWORD version;
    DWORD encoding;
    DWORD lineEnding;
    DWORD pathLength;
    DWORD textLength;
};

struct Snapshot
{
    Encoding encoding;
    LineEnding lineEnding;
    std::wstring original;
    std::wstring text;
};

struct Entry
{
    std::wstring id;
    FILETIME written;
    bool cleared;
    std::wstring original;
    std::wstring preview;
};

std::wstring directory;
std::wstring activeId;
HANDLE activeClaim = nullptr;
std::future<bool> pendingWrite;
bool needsWrite = false;
bool writing = false;

std::wstring DraftPath(const std::wstring &id, bool cleared)
{
    return directory + L"\\" + id + (cleared ? L".cleared" : L".draft");
}

bool ValidId(const std::wstring &id)
{
    GUID guid{};
    wchar_t canonical[39]{};
    return id.size() == 38 && SUCCEEDED(CLSIDFromString(id.c_str(), &guid)) &&
           StringFromGUID2(guid, canonical, ARRAYSIZE(canonical)) &&
           _wcsicmp(id.c_str(), canonical) == 0;
}

HANDLE Claim(const std::wstring &id)
{
    std::wstring key = id;
    CharUpperBuffW(key.data(), static_cast<DWORD>(key.size()));
    const std::wstring name = L"Global\\Scratchpad.Recovery." + key;
    HANDLE mutex = CreateMutexW(nullptr, FALSE, name.c_str());
    if (!mutex)
        return nullptr;
    const DWORD result = WaitForSingleObject(mutex, 0);
    if (result == WAIT_OBJECT_0 || result == WAIT_ABANDONED)
        return mutex;
    CloseHandle(mutex);
    return nullptr;
}

void Release(HANDLE claim)
{
    ReleaseMutex(claim);
    CloseHandle(claim);
}

bool ReadBytes(HANDLE file, void *data, DWORD size)
{
    DWORD count = 0;
    return !size || (ReadFile(file, data, size, &count, nullptr) && count == size);
}

bool WriteBytes(HANDLE file, const void *data, DWORD size)
{
    DWORD count = 0;
    return !size || (WriteFile(file, data, size, &count, nullptr) && count == size);
}

bool ReadSnapshot(const std::wstring &path, Snapshot &snapshot, DWORD textLimit = MAXDWORD)
{
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE,
                              nullptr, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return false;

    Header header{};
    LARGE_INTEGER size{};
    bool ok = GetFileSizeEx(file, &size) && ReadBytes(file, &header, sizeof(header)) &&
              header.version == 1 && header.encoding <= static_cast<DWORD>(Encoding::ANSI) &&
              header.lineEnding <= static_cast<DWORD>(LineEnding::CR) &&
              header.pathLength <= 32767 && header.textLength <= MAXDWORD / sizeof(wchar_t);
    const auto characters = static_cast<LONGLONG>(header.pathLength) + header.textLength;
    ok = ok && size.QuadPart == static_cast<LONGLONG>(sizeof(header)) +
                               characters * static_cast<LONGLONG>(sizeof(wchar_t));
    if (ok)
    {
        snapshot.encoding = static_cast<Encoding>(header.encoding);
        snapshot.lineEnding = static_cast<LineEnding>(header.lineEnding);
        snapshot.original.resize(header.pathLength);
        ok = ReadBytes(file, snapshot.original.data(), header.pathLength * sizeof(wchar_t)) &&
             snapshot.original.find(L'\0') == std::wstring::npos;
        if (ok)
        {
            const DWORD count = (std::min)(header.textLength, textLimit);
            snapshot.text.resize(count);
            ok = ReadBytes(file, snapshot.text.data(), count * sizeof(wchar_t));
        }
    }
    CloseHandle(file);
    return ok;
}

bool WriteSnapshot(const std::wstring &path, const Snapshot &snapshot)
{
    if (snapshot.original.size() > 32767 || snapshot.text.size() > MAXDWORD / sizeof(wchar_t))
        return false;

    const auto temporary = path + L".tmp";
    HANDLE file = CreateFileW(temporary.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                              FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return false;

    const Header header{1, static_cast<DWORD>(snapshot.encoding), static_cast<DWORD>(snapshot.lineEnding),
                        static_cast<DWORD>(snapshot.original.size()), static_cast<DWORD>(snapshot.text.size())};
    const bool written = WriteBytes(file, &header, sizeof(header)) &&
                         WriteBytes(file, snapshot.original.data(), header.pathLength * sizeof(wchar_t)) &&
                         WriteBytes(file, snapshot.text.data(), header.textLength * sizeof(wchar_t)) &&
                         FlushFileBuffers(file);
    CloseHandle(file);

    Snapshot verified{};
    if (written && ReadSnapshot(temporary, verified) &&
        verified.encoding == snapshot.encoding && verified.lineEnding == snapshot.lineEnding &&
        verified.original == snapshot.original && verified.text == snapshot.text &&
        MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        return true;

    DeleteFileW(temporary.c_str());
    return false;
}

bool BeginWrite()
{
    if (directory.empty())
        return false;
    if (!activeClaim)
    {
        GUID guid{};
        wchar_t id[39]{};
        if (FAILED(CoCreateGuid(&guid)) || !StringFromGUID2(guid, id, ARRAYSIZE(id)))
            return false;
        activeClaim = Claim(id);
        if (!activeClaim)
            return false;
        activeId = id;
    }

    try
    {
        Snapshot snapshot{g_state.encoding, g_state.lineEnding, g_state.filePath, GetEditorText()};
        pendingWrite = std::async(std::launch::async, WriteSnapshot, DraftPath(activeId, false), std::move(snapshot));
        writing = true;
        needsWrite = false;
        return true;
    }
    catch (...)
    {
        return false;
    }
}

void FinishWrite()
{
    if (!writing)
        return;
    writing = false;
    try
    {
        if (!pendingWrite.get())
            needsWrite = true;
    }
    catch (...)
    {
        needsWrite = true;
    }
}

void ReleaseActive()
{
    if (activeClaim)
        Release(activeClaim);
    activeClaim = nullptr;
    activeId.clear();
    needsWrite = false;
}

std::vector<Entry> ListEntries(bool includeCleared)
{
    std::vector<Entry> entries;
    if (directory.empty())
        return entries;
    WIN32_FIND_DATAW data{};
    HANDLE search = FindFirstFileW((directory + L"\\{*").c_str(), &data);
    if (search == INVALID_HANDLE_VALUE)
        return entries;
    do
    {
        const std::wstring name = data.cFileName;
        const auto id = name.substr(0, 38);
        if (name.size() <= 38 || id == activeId || !ValidId(id) ||
            (data.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)))
            continue;
        const auto suffix = name.substr(38);
        const bool cleared = suffix == L".cleared";
        if (suffix != L".draft" && !(includeCleared && cleared))
            continue;
        HANDLE claim = Claim(id);
        if (!claim)
            continue;
        Snapshot snapshot{};
        if (ReadSnapshot(DraftPath(id, cleared), snapshot, includeCleared ? 48 : 0))
        {
            for (auto &character : snapshot.text)
                if (character < L' ')
                    character = L' ';
            entries.push_back({id, data.ftLastWriteTime, cleared, std::move(snapshot.original),
                               std::move(snapshot.text)});
        }
        Release(claim);
    } while (FindNextFileW(search, &data));
    FindClose(search);
    std::sort(entries.begin(), entries.end(), [](const Entry &left, const Entry &right)
    {
        return CompareFileTime(&left.written, &right.written) > 0;
    });
    return entries;
}

bool Restore(const std::wstring &id, bool cleared, bool replace)
{
    HANDLE claim = Claim(id);
    if (!claim)
    {
        if (replace)
            MessageBoxW(g_hwndMain, L"The selected draft is in use.", L"Scratchpad", MB_ICONINFORMATION);
        return false;
    }
    Snapshot snapshot{};
    if (!ReadSnapshot(DraftPath(id, cleared), snapshot))
    {
        Release(claim);
        if (replace)
            MessageBoxW(g_hwndMain, L"The selected draft could not be read.", L"Scratchpad", MB_ICONERROR);
        return false;
    }
    if (replace && (!ConfirmDiscard() || !DiscardRecovery()))
    {
        Release(claim);
        return false;
    }
    if (cleared && !MoveFileExW(DraftPath(id, true).c_str(), DraftPath(id, false).c_str(),
                                MOVEFILE_WRITE_THROUGH))
    {
        needsWrite = g_state.modified;
        Release(claim);
        MessageBoxW(g_hwndMain, L"The selected draft could not be reopened.", L"Scratchpad", MB_ICONERROR);
        return false;
    }
    activeId = id;
    activeClaim = claim;
    SetEditorText(snapshot.text);
    g_state.filePath = std::move(snapshot.original);
    g_state.recovered = true;
    g_state.encoding = snapshot.encoding;
    g_state.lineEnding = snapshot.lineEnding;
    g_state.modified = true;
    needsWrite = false;
    UpdateTitle();
    UpdateStatus();
    return true;
}

void OpenRecoveryWindow(const std::wstring &id)
{
    wchar_t executable[32768]{};
    const DWORD length = GetModuleFileNameW(nullptr, executable, ARRAYSIZE(executable));
    if (!length || length == ARRAYSIZE(executable))
        return;
    std::wstring command = L"\"" + std::wstring(executable) + L"\" --recover=" + id;
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    if (CreateProcessW(executable, command.data(), nullptr, nullptr, FALSE, 0,
                       nullptr, nullptr, &startup, &process))
    {
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
    }
}

INT_PTR CALLBACK RecoveryDialog(HWND dialog, UINT message, WPARAM wParam, LPARAM lParam)
{
    if (message == WM_INITDIALOG)
    {
        const auto &entries = *reinterpret_cast<const std::vector<Entry> *>(lParam);
        for (size_t index = 0; index < entries.size(); ++index)
        {
            const auto &entry = entries[index];
            SYSTEMTIME utc{}, local{};
            wchar_t date[64]{}, time[64]{};
            if (FileTimeToSystemTime(&entry.written, &utc) &&
                SystemTimeToTzSpecificLocalTime(nullptr, &utc, &local))
            {
                GetDateFormatW(LOCALE_USER_DEFAULT, DATE_SHORTDATE, &local, nullptr, date, ARRAYSIZE(date));
                GetTimeFormatW(LOCALE_USER_DEFAULT, 0, &local, nullptr, time, ARRAYSIZE(time));
            }
            std::wstring label = std::wstring(date) + L" " + time + L"   " +
                                 (entry.original.empty() ? L"Untitled" : PathFindFileNameW(entry.original.c_str()));
            if (entry.cleared)
                label += L" (discarded)";
            if (!entry.preview.empty())
                label += L"   " + entry.preview;
            const LRESULT row = SendDlgItemMessageW(dialog, IDC_RECOVERY_LIST, LB_ADDSTRING, 0,
                                                   reinterpret_cast<LPARAM>(label.c_str()));
            if (row >= 0)
                SendDlgItemMessageW(dialog, IDC_RECOVERY_LIST, LB_SETITEMDATA, row, index);
        }
        SendDlgItemMessageW(dialog, IDC_RECOVERY_LIST, LB_SETCURSEL, 0, 0);
        return TRUE;
    }
    if (message == WM_COMMAND)
    {
        if (LOWORD(wParam) == IDOK ||
            (LOWORD(wParam) == IDC_RECOVERY_LIST && HIWORD(wParam) == LBN_DBLCLK))
        {
            const auto row = SendDlgItemMessageW(dialog, IDC_RECOVERY_LIST, LB_GETCURSEL, 0, 0);
            if (row != LB_ERR)
            {
                const auto index = SendDlgItemMessageW(dialog, IDC_RECOVERY_LIST, LB_GETITEMDATA, row, 0);
                if (index != LB_ERR)
                    EndDialog(dialog, index + 1);
            }
            return TRUE;
        }
        if (LOWORD(wParam) == IDCANCEL)
        {
            EndDialog(dialog, 0);
            return TRUE;
        }
    }
    return FALSE;
}
}

bool StartRecovery(const std::wstring &argument)
{
    PWSTR local = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, KF_FLAG_CREATE, nullptr, &local)))
    {
        const std::wstring root = std::wstring(local) + L"\\Scratchpad";
        CoTaskMemFree(local);
        const auto path = root + L"\\Recovery";
        const int result = SHCreateDirectoryExW(nullptr, path.c_str(), nullptr);
        if (result == ERROR_SUCCESS || result == ERROR_ALREADY_EXISTS || result == ERROR_FILE_EXISTS)
            directory = path;
    }

    SetTimer(g_hwndMain, RecoveryTimer, 1000, nullptr);
    RegisterApplicationRestart(L"--restore-session", 0);
    const std::wstring prefix = L"--recover=";
    if (argument.compare(0, prefix.size(), prefix) == 0)
    {
        const auto id = argument.substr(prefix.size());
        return !directory.empty() && ValidId(id) && Restore(id, false, false);
    }
    if (directory.empty() || (!argument.empty() && argument != L"--restore-session"))
        return true;

    bool restored = false;
    for (const auto &entry : ListEntries(false))
    {
        if (restored)
            OpenRecoveryWindow(entry.id);
        else
            restored = Restore(entry.id, false, false);
    }
    return true;
}

void RecoveryChanged()
{
    needsWrite = true;
}

void RecoveryTick()
{
    if (writing && pendingWrite.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
        FinishWrite();
    if (g_state.modified && needsWrite && !writing)
        BeginWrite();
}

bool FlushRecovery()
{
    FinishWrite();
    if (!g_state.modified || !needsWrite)
        return true;
    if (!BeginWrite())
        return false;
    FinishWrite();
    return !needsWrite;
}

bool DiscardRecovery()
{
    if (!g_state.modified)
        return true;
    if (!FlushRecovery() ||
        !MoveFileExW(DraftPath(activeId, false).c_str(), DraftPath(activeId, true).c_str(), MOVEFILE_WRITE_THROUGH))
    {
        MessageBoxW(g_hwndMain, L"The draft could not be moved to recovery.", L"Scratchpad", MB_ICONERROR);
        return false;
    }
    ReleaseActive();
    return true;
}

void RetireRecovery()
{
    FinishWrite();
    const bool removed = !activeClaim || DeleteFileW(DraftPath(activeId, false).c_str()) ||
                         GetLastError() == ERROR_FILE_NOT_FOUND;
    ReleaseActive();
    if (!removed)
    {
        MessageBoxW(g_hwndMain, L"The document was saved, but its recovery snapshot could not be removed.",
                    L"Scratchpad", MB_ICONWARNING);
    }
}

void ShowRecovery()
{
    auto entries = ListEntries(true);
    if (entries.empty())
    {
        MessageBoxW(g_hwndMain, L"No drafts are available to recover.", L"Scratchpad", MB_ICONINFORMATION);
        return;
    }
    const INT_PTR selection = DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDD_RECOVERY),
                                              g_hwndMain, RecoveryDialog, reinterpret_cast<LPARAM>(&entries));
    if (selection > 0 && static_cast<size_t>(selection) <= entries.size())
    {
        const auto &entry = entries[selection - 1];
        Restore(entry.id, entry.cleared, true);
    }
}
