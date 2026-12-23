#include "recovery.h"

#include <shlobj.h>
#include <shlwapi.h>
#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <cwchar>
#include <future>
#include <set>
#include <vector>

#include "commands.h"
#include "core/globals.h"
#include "core/recovery_schedule.h"
#include "editor.h"
#include "lang/lang.h"
#include "resource.h"
#include "ui.h"

#ifndef RESTART_MAX_CMD_LINE
#define RESTART_MAX_CMD_LINE 1024
#endif

// Recovery folder layout, one set of files per draft, named by its GUID:
//   {id}.draft    the latest verified snapshot of a document with unsaved changes; reopens on startup
//   {id}.cleared  a draft whose window was closed or discarded on purpose; only listed in Recover Draft
//   {id}.window   where the draft's window was, so a reopened draft returns to the same place
//   *.tmp         a write in progress; left behind only by a crash
namespace
{
// Cleared drafts older than this, or beyond the newest KeepCleared, are deleted on startup.
// Drafts that reopen on startup are never deleted, however old.
constexpr unsigned long long KeepDays = 3;
constexpr size_t KeepCleared = 20;
constexpr DWORD PlacementVersion = 1;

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

struct PlacementRecord
{
    DWORD version;
    WINDOWPLACEMENT placement;
};

std::wstring directory;
std::wstring activeId;
HANDLE activeClaim = nullptr;
std::future<bool> pendingWrite;
bool needsWrite = false;
bool writing = false;
// When the active draft's last snapshot started (GetTickCount64), or 0 before its first. Large
// documents wait RecoverySnapshotInterval after it before RecoveryTick takes another; flushes don't.
ULONGLONG lastSnapshotStart = 0;
// The active draft has a verified snapshot on disk, so a restart can reopen it.
bool draftWritten = false;
// Set between WM_QUERYENDSESSION and a cancelled WM_ENDSESSION: closing then keeps the draft.
bool sessionEnding = false;
bool blockingShutdown = false;
WINDOWPLACEMENT savedPlacement{};
std::wstring registeredRestart;
// Marks a shown Scratchpad window, so --exit finds it among windows of the same class.
constexpr wchar_t WindowProperty[] = L"Scratchpad.Window";
// AcceptExitRequest's reply when the window has backed up and is closing.
constexpr LRESULT ExitAccepted = 0x5C7A;
// How long --exit waits for each window to answer, and for all of them to finish closing.
constexpr DWORD ExitReplyTimeout = 10000;
constexpr ULONGLONG ExitWaitTimeout = 30000;

std::wstring RecoveryPath(const std::wstring &id, const wchar_t *suffix)
{
    return directory + L"\\" + id + suffix;
}

std::wstring DraftPath(const std::wstring &id, bool cleared)
{
    return RecoveryPath(id, cleared ? L".cleared" : L".draft");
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
    const std::wstring name = L"Local\\Scratchpad.Recovery." + key;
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

bool Exists(const std::wstring &path)
{
    return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

bool DeleteIfPresent(const std::wstring &path)
{
    return DeleteFileW(path.c_str()) || GetLastError() == ERROR_FILE_NOT_FOUND;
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

bool ReadPlacement(const std::wstring &id, WINDOWPLACEMENT &placement)
{
    HANDLE file = CreateFileW(RecoveryPath(id, L".window").c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE,
                              nullptr, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return false;
    PlacementRecord record{};
    LARGE_INTEGER size{};
    const bool ok = GetFileSizeEx(file, &size) && size.QuadPart == sizeof(record) &&
                    ReadBytes(file, &record, sizeof(record)) && record.version == PlacementVersion &&
                    record.placement.length == sizeof(WINDOWPLACEMENT);
    CloseHandle(file);
    if (ok)
        placement = record.placement;
    return ok;
}

bool WritePlacement(const std::wstring &id, const WINDOWPLACEMENT &placement)
{
    const auto path = RecoveryPath(id, L".window");
    const auto temporary = path + L".tmp";
    HANDLE file = CreateFileW(temporary.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                              FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return false;
    const PlacementRecord record{PlacementVersion, placement};
    const bool written = WriteBytes(file, &record, sizeof(record)) && FlushFileBuffers(file);
    CloseHandle(file);
    if (written && MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        return true;
    DeleteFileW(temporary.c_str());
    return false;
}

// "--window=left,top,right,bottom,show,flags": where a window without a draft was, for its restart.
std::wstring PlacementArgument(const WINDOWPLACEMENT &placement)
{
    wchar_t text[128]{};
    swprintf(text, ARRAYSIZE(text), L"--window=%ld,%ld,%ld,%ld,%u,%u",
             placement.rcNormalPosition.left, placement.rcNormalPosition.top,
             placement.rcNormalPosition.right, placement.rcNormalPosition.bottom,
             placement.showCmd, placement.flags);
    return text;
}

bool ParsePlacement(const std::wstring &text, WINDOWPLACEMENT &placement)
{
    // "left,top,right,bottom,show,flags", with nothing after the last number.
    long values[6] = {};
    const wchar_t *p = text.c_str();
    for (int i = 0; i < 6; ++i)
    {
        if (i > 0)
        {
            if (*p != L',')
                return false;
            ++p;
        }
        if (*p == L' ' || *p == L'\t' || *p == L'+' || (i >= 4 && *p == L'-'))
            return false;
        wchar_t *end = nullptr;
        errno = 0;
        values[i] = i < 4 ? wcstol(p, &end, 10) : static_cast<long>(wcstoul(p, &end, 10));
        if (end == p || errno == ERANGE)
            return false;
        p = end;
    }
    if (*p != L'\0')
        return false;
    const long left = values[0], top = values[1], right = values[2], bottom = values[3];
    const unsigned show = static_cast<unsigned>(values[4]), flags = static_cast<unsigned>(values[5]);
    if (right <= left || bottom <= top)
        return false;
    placement = {};
    placement.length = sizeof(placement);
    placement.rcNormalPosition = {left, top, right, bottom};
    placement.showCmd = show;
    placement.flags = flags;
    return true;
}

std::wstring Unquote(std::wstring text)
{
    const auto first = text.find_first_not_of(L' ');
    if (first == std::wstring::npos)
        return L"";
    text = text.substr(first, text.find_last_not_of(L' ') - first + 1);
    if (text.size() >= 2 && text.front() == L'"' && text.back() == L'"')
        text = text.substr(1, text.size() - 2);
    return text;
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
        draftWritten = false;
        savedPlacement = {};
    }

    try
    {
        Snapshot snapshot{g_state.encoding, g_state.lineEnding, g_state.filePath, GetEditorText()};
        pendingWrite = std::async(std::launch::async, WriteSnapshot, DraftPath(activeId, false), std::move(snapshot));
        writing = true;
        needsWrite = false;
        lastSnapshotStart = GetTickCount64();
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
        if (pendingWrite.get())
            draftWritten = true;
        else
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
    draftWritten = false;
    savedPlacement = {};
    // A new draft has nothing on disk yet, so its first snapshot is never held back.
    lastSnapshotStart = 0;
}

// Deletes the active draft and its window placement. Succeeds when there is none.
bool RemoveDraft()
{
    if (!activeClaim)
        return true;
    const bool removed = DeleteIfPresent(DraftPath(activeId, false));
    DeleteIfPresent(RecoveryPath(activeId, L".window"));
    return removed;
}

// Keeps the active draft's latest text as a cleared draft: listed in Recover Draft, never reopened on
// startup. An empty document is not worth keeping, so its draft is deleted instead.
bool SetAside()
{
    if (GetEditorTextLength() == 0)
    {
        FinishWrite();
        const bool removed = RemoveDraft();
        if (removed)
            ReleaseActive();
        return removed;
    }
    if (!FlushRecovery())
        return false;
    if (activeClaim && !MoveFileExW(DraftPath(activeId, false).c_str(), DraftPath(activeId, true).c_str(),
                                    MOVEFILE_WRITE_THROUGH) &&
        GetLastError() != ERROR_FILE_NOT_FOUND)
        return false;
    ReleaseActive();
    return true;
}

// Registers how Windows should start this window again after a crash, a hang, an update or a restart:
// its own draft if it has one, otherwise the file it shows, at the same place. Also keeps the draft's
// window placement current.
void UpdateSession()
{
    WINDOWPLACEMENT placement{};
    placement.length = sizeof(placement);
    if (!g_hwndMain || !IsWindowVisible(g_hwndMain) || !GetWindowPlacement(g_hwndMain, &placement))
        return;

    if (activeClaim && draftWritten && std::memcmp(&placement, &savedPlacement, sizeof(placement)) != 0 &&
        WritePlacement(activeId, placement))
        savedPlacement = placement;

    std::wstring command;
    if (activeClaim && draftWritten)
        command = L"--recover=" + activeId;
    else
    {
        command = PlacementArgument(placement);
        if (!g_state.filePath.empty() && command.size() + g_state.filePath.size() + 3 < RESTART_MAX_CMD_LINE)
            command += L" \"" + g_state.filePath + L"\"";
    }
    if (command != registeredRestart && SUCCEEDED(RegisterApplicationRestart(command.c_str(), 0)))
        registeredRestart = command;
}

// Backs up everything a restart needs to bring this window back. Returns whether unsaved text is safe.
bool Preserve()
{
    const bool flushed = FlushRecovery();
    savedPlacement = {};
    UpdateSession();
    return flushed;
}

std::vector<Entry> ListEntries(bool includeCleared, size_t *unreadable = nullptr)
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
        else if (unreadable)
            ++*unreadable;
        Release(claim);
    } while (FindNextFileW(search, &data));
    FindClose(search);
    std::sort(entries.begin(), entries.end(), [](const Entry &left, const Entry &right)
    {
        return CompareFileTime(&left.written, &right.written) > 0;
    });
    return entries;
}

// Deletes cleared drafts past retention, writes a crash left unfinished, and placements whose draft
// is gone. Anything another window holds is skipped.
void Tidy()
{
    if (directory.empty())
        return;
    struct Item
    {
        std::wstring id;
        std::wstring name;
        FILETIME written;
    };
    std::vector<Item> cleared, loose;
    WIN32_FIND_DATAW data{};
    HANDLE search = FindFirstFileW((directory + L"\\{*").c_str(), &data);
    if (search == INVALID_HANDLE_VALUE)
        return;
    do
    {
        const std::wstring name = data.cFileName;
        if (name.size() <= 38 || (data.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)))
            continue;
        const auto id = name.substr(0, 38);
        if (!ValidId(id))
            continue;
        const auto suffix = name.substr(38);
        if (suffix == L".cleared")
            cleared.push_back({id, name, data.ftLastWriteTime});
        else if (suffix == L".window" ||
                 (suffix.size() > 4 && _wcsicmp(suffix.c_str() + suffix.size() - 4, L".tmp") == 0))
            loose.push_back({id, name, data.ftLastWriteTime});
    } while (FindNextFileW(search, &data));
    FindClose(search);

    std::sort(cleared.begin(), cleared.end(), [](const Item &left, const Item &right)
    {
        return CompareFileTime(&left.written, &right.written) > 0;
    });
    FILETIME now{};
    GetSystemTimeAsFileTime(&now);
    ULARGE_INTEGER limit{};
    limit.LowPart = now.dwLowDateTime;
    limit.HighPart = now.dwHighDateTime;
    const unsigned long long age = KeepDays * 24ull * 60 * 60 * 10000000;
    limit.QuadPart = limit.QuadPart > age ? limit.QuadPart - age : 0;
    for (size_t index = 0; index < cleared.size(); ++index)
    {
        ULARGE_INTEGER written{};
        written.LowPart = cleared[index].written.dwLowDateTime;
        written.HighPart = cleared[index].written.dwHighDateTime;
        if (index < KeepCleared && written.QuadPart >= limit.QuadPart)
            continue;
        HANDLE claim = Claim(cleared[index].id);
        if (!claim)
            continue;
        if (DeleteFileW(DraftPath(cleared[index].id, true).c_str()))
            DeleteFileW(RecoveryPath(cleared[index].id, L".window").c_str());
        Release(claim);
    }

    for (const auto &item : loose)
    {
        const bool placement = item.name.size() == 38 + 7;
        if (placement && (Exists(DraftPath(item.id, false)) || Exists(DraftPath(item.id, true))))
            continue;
        HANDLE claim = Claim(item.id);
        if (!claim)
            continue;
        DeleteFileW((directory + L"\\" + item.name).c_str());
        Release(claim);
    }
}

bool Restore(const std::wstring &id, bool cleared, bool replace)
{
    HANDLE claim = Claim(id);
    if (!claim)
    {
        if (replace)
            MessageBoxW(g_hwndMain, GetLangStrings().msgRecoveryDraftInUse.c_str(), GetLangStrings().appName.c_str(),
                        MB_ICONINFORMATION);
        return false;
    }
    Snapshot snapshot{};
    if (!ReadSnapshot(DraftPath(id, cleared), snapshot))
    {
        Release(claim);
        if (replace)
            MessageBoxW(g_hwndMain, GetLangStrings().msgRecoveryDraftUnreadable.c_str(), GetLangStrings().appName.c_str(),
                        MB_ICONERROR);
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
        MessageBoxW(g_hwndMain, GetLangStrings().msgRecoveryCannotReopen.c_str(), GetLangStrings().appName.c_str(),
                    MB_ICONERROR);
        return false;
    }
    activeId = id;
    activeClaim = claim;
    draftWritten = true;
    savedPlacement = {};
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
    startup.dwFlags = STARTF_USESHOWWINDOW;
    startup.wShowWindow = SW_SHOWNOACTIVATE;
    PROCESS_INFORMATION process{};
    if (CreateProcessW(executable, command.data(), nullptr, nullptr, FALSE, 0,
                       nullptr, nullptr, &startup, &process))
    {
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
    }
}

// Reopens every draft no window holds. With adopt, this window takes the newest one and the others
// get their own windows. Returns whether this window took one.
bool ReopenDrafts(bool adopt, LaunchPlan &plan)
{
    size_t unreadable = 0;
    bool adopted = false;
    for (const auto &entry : ListEntries(false, &unreadable))
    {
        if (adopt && !adopted)
        {
            adopted = Restore(entry.id, false, false);
            if (adopted)
                plan.placed = ReadPlacement(entry.id, plan.placement);
            continue;
        }
        OpenRecoveryWindow(entry.id);
    }
    if (unreadable)
        plan.warning = GetLangStrings().msgRecoverySomeUnreadable;
    return adopted;
}

// Moves a saved position that no connected monitor shows back onto the nearest one.
void FitOnMonitor(RECT &rect)
{
    if (MonitorFromRect(&rect, MONITOR_DEFAULTTONULL))
        return;
    MONITORINFO monitor{};
    monitor.cbSize = sizeof(monitor);
    if (!GetMonitorInfoW(MonitorFromRect(&rect, MONITOR_DEFAULTTONEAREST), &monitor))
        return;
    const RECT &work = monitor.rcWork;
    const LONG width = (std::min)(rect.right - rect.left, work.right - work.left);
    const LONG height = (std::min)(rect.bottom - rect.top, work.bottom - work.top);
    const LONG left = (std::max)(work.left, (std::min)(rect.left, work.right - width));
    const LONG top = (std::max)(work.top, (std::min)(rect.top, work.bottom - height));
    rect = {left, top, left + width, top + height};
}

INT_PTR CALLBACK RecoveryDialog(HWND dialog, UINT message, WPARAM wParam, LPARAM lParam)
{
    if (message == WM_INITDIALOG)
    {
        const auto &lang = GetLangStrings();
        SetWindowTextW(dialog, lang.dialogRecoverDraft.c_str());
        SetDlgItemTextW(dialog, IDOK, lang.dialogRecover.c_str());
        SetDlgItemTextW(dialog, IDCANCEL, lang.dialogCancel.c_str());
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
            const std::wstring name = entry.original.empty() ? lang.untitled : PathFindFileNameW(entry.original.c_str());
            std::wstring label = FormatLang(lang.recoveryEntryFormat,
                                            {date, time, name, entry.cleared ? lang.recoveryEntryClosed : L""});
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

// Command lines:
//   (none)               restore the newest draft no window holds here, the others in their own windows
//   "path"               open the file, and reopen drafts no window holds in their own windows
//   --recover={id}       reopen one draft where its window was (Windows' restart of a window with a draft)
//   --window=... ["path"] reopen a window without a draft where it was (Windows' restart of one)
//   --restore-session    reopen drafts no window holds; exit quietly when there are none (older builds'
//                        restart command)
LaunchPlan StartRecovery(const std::wstring &argument)
{
    LaunchPlan plan{};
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
    if (directory.empty())
        plan.warning = GetLangStrings().msgRecoveryNoFolder;
    SetTimer(g_hwndMain, RecoveryTimer, 1000, nullptr);

    const std::wstring recover = L"--recover=", window = L"--window=";
    if (argument.compare(0, recover.size(), recover) == 0)
    {
        const auto id = argument.substr(recover.size());
        plan.background = true;
        plan.quit = directory.empty() || !ValidId(id) || !Restore(id, false, false);
        if (!plan.quit)
            plan.placed = ReadPlacement(id, plan.placement);
        return plan;
    }
    if (argument.compare(0, window.size(), window) == 0)
    {
        const auto end = argument.find(L' ');
        plan.background = true;
        plan.placed = ParsePlacement(argument.substr(window.size(), end == std::wstring::npos
                                                                        ? std::wstring::npos
                                                                        : end - window.size()),
                                     plan.placement);
        if (end != std::wstring::npos)
            plan.path = Unquote(argument.substr(end + 1));
        return plan;
    }
    if (argument == L"--restore-session")
    {
        plan.background = true;
        Tidy();
        plan.quit = !ReopenDrafts(true, plan);
        return plan;
    }

    plan.path = Unquote(argument);
    Tidy();
    ReopenDrafts(plan.path.empty(), plan);
    return plan;
}

void ShowLaunchWindow(HWND hwnd, const LaunchPlan &plan, int nCmdShow)
{
    SetPropW(hwnd, WindowProperty, reinterpret_cast<HANDLE>(1));
    if (!plan.placed)
        ShowWindow(hwnd, plan.background ? SW_SHOWNOACTIVATE : nCmdShow);
    else
    {
        WINDOWPLACEMENT placement = plan.placement;
        placement.length = sizeof(placement);
        FitOnMonitor(placement.rcNormalPosition);
        const UINT shown = placement.showCmd;
        const bool restoreToMaximized = (placement.flags & WPF_RESTORETOMAXIMIZED) != 0;
        placement.showCmd = SW_HIDE;
        placement.flags = 0;
        // Moving onto a monitor with other scaling resizes the window for its DPI; place it again
        // once the DPI settles so it keeps its saved size.
        for (int attempt = 0; attempt < 3; ++attempt)
        {
            const UINT dpi = GetWindowDpi(hwnd);
            SetWindowPlacement(hwnd, &placement);
            if (GetWindowDpi(hwnd) == dpi)
                break;
        }
        int show = plan.background ? SW_SHOWNOACTIVATE : SW_SHOWNORMAL;
        if (shown == SW_SHOWMAXIMIZED)
            show = SW_SHOWMAXIMIZED;
        else if (shown == SW_SHOWMINIMIZED || shown == SW_MINIMIZE || shown == SW_SHOWMINNOACTIVE)
            show = plan.background ? SW_SHOWMINNOACTIVE : restoreToMaximized ? SW_SHOWMAXIMIZED : SW_SHOWNORMAL;
        ShowWindow(hwnd, show);
    }
    UpdateWindow(hwnd);
    UpdateSession();
    if (!plan.warning.empty())
        MessageBoxW(hwnd, plan.warning.c_str(), GetLangStrings().appName.c_str(), MB_ICONWARNING);
}

void RecoveryChanged()
{
    needsWrite = true;
}

namespace
{
// Whether enough time has passed since the last snapshot for one more of a document this size. Only
// RecoveryTick waits for this; FlushRecovery always writes at once.
bool SnapshotDue()
{
    if (!lastSnapshotStart)
        return true;
    const unsigned long interval = RecoverySnapshotInterval(GetEditorTextLength());
    return !interval || GetTickCount64() - lastSnapshotStart >= interval;
}
}

void RecoveryTick()
{
    if (writing && pendingWrite.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
        FinishWrite();
    if (g_state.modified && needsWrite && !writing && SnapshotDue())
        BeginWrite();
    UpdateSession();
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
    if (!SetAside())
    {
        MessageBoxW(g_hwndMain, GetLangStrings().msgRecoveryCannotSetAside.c_str(), GetLangStrings().appName.c_str(),
                    MB_ICONERROR);
        return false;
    }
    return true;
}

void CloseRecovery()
{
    // A draft that cannot be set aside stays a draft and reopens next time, which loses nothing.
    if (g_state.modified)
        SetAside();
    FinishWrite();
}

void RetireRecovery()
{
    FinishWrite();
    const bool removed = RemoveDraft();
    ReleaseActive();
    if (!removed)
    {
        MessageBoxW(g_hwndMain, GetLangStrings().msgRecoveryCannotRemove.c_str(),
                    GetLangStrings().appName.c_str(), MB_ICONWARNING);
    }
}

void ShowRecovery()
{
    auto entries = ListEntries(true);
    if (entries.empty())
    {
        MessageBoxW(g_hwndMain, GetLangStrings().msgRecoveryNoDrafts.c_str(), GetLangStrings().appName.c_str(),
                    MB_ICONINFORMATION);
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

bool QueryEndSession(HWND hwnd)
{
    sessionEnding = true;
    if (Preserve() || !g_state.modified)
        return true;
    // The unsaved text could not be backed up, so let Windows show why this window holds up the restart.
    blockingShutdown = ShutdownBlockReasonCreate(hwnd, GetLangStrings().recoveryShutdownReason.c_str());
    return false;
}

void EndSession(HWND hwnd, bool ending)
{
    if (blockingShutdown)
        ShutdownBlockReasonDestroy(hwnd);
    blockingShutdown = false;
    sessionEnding = ending;
    if (ending)
        Preserve();
}

bool SessionEnding()
{
    return sessionEnding;
}

namespace
{
BOOL CALLBACK CollectWindow(HWND hwnd, LPARAM data)
{
    wchar_t name[32]{};
    if (GetClassNameW(hwnd, name, ARRAYSIZE(name)) && wcscmp(name, L"NotepadClass") == 0 &&
        GetPropW(hwnd, WindowProperty))
        reinterpret_cast<std::vector<HWND> *>(data)->push_back(hwnd);
    return TRUE;
}
}

UINT ExitRequestMessage()
{
    static const UINT message = RegisterWindowMessageW(L"Scratchpad.ExitRequest");
    return message;
}

LRESULT AcceptExitRequest(HWND hwnd)
{
    // A dialog or a save prompt is open: the user is in the middle of something, so decline.
    if (!IsWindowEnabled(hwnd) || g_state.closing)
        return 0;
    // Exiting on request keeps the draft, as signing out does, so it reopens without a prompt.
    const bool wasEnding = sessionEnding;
    sessionEnding = true;
    if (!Preserve() && g_state.modified)
    {
        sessionEnding = wasEnding;
        return 0;
    }
    PostMessageW(hwnd, WM_CLOSE, 0, 0);
    return ExitAccepted;
}

void ForgetWindow(HWND hwnd)
{
    RemovePropW(hwnd, WindowProperty);
}

int RequestExit()
{
    std::vector<HWND> windows;
    EnumWindows(CollectWindow, reinterpret_cast<LPARAM>(&windows));
    std::vector<HANDLE> closing;
    bool declined = false;
    for (HWND window : windows)
    {
        DWORD id = 0;
        GetWindowThreadProcessId(window, &id);
        if (!id || id == GetCurrentProcessId())
            continue;
        HANDLE process = OpenProcess(SYNCHRONIZE, FALSE, id);
        DWORD_PTR reply = 0;
        if (SendMessageTimeoutW(window, ExitRequestMessage(), 0, 0, SMTO_ABORTIFHUNG, ExitReplyTimeout, &reply) &&
            reply == static_cast<DWORD_PTR>(ExitAccepted))
        {
            if (process)
                closing.push_back(process);
        }
        else
        {
            declined = true;
            if (process)
                CloseHandle(process);
        }
    }
    const ULONGLONG deadline = GetTickCount64() + ExitWaitTimeout;
    for (HANDLE process : closing)
    {
        const ULONGLONG now = GetTickCount64();
        if (WaitForSingleObject(process, now < deadline ? static_cast<DWORD>(deadline - now) : 0) != WAIT_OBJECT_0)
            declined = true;
        CloseHandle(process);
    }
    return declined ? 1 : 0;
}
