#include "core/safe_write.h"

#include <shlobj.h>

namespace
{
bool Exists(const std::wstring &path)
{
    return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

// The base name if no file has it, else the base name with -2, -3... appended.
std::wstring UnusedName(const std::wstring &base)
{
    if (!Exists(base))
        return base;
    for (int number = 2; number < 1000; ++number)
    {
        const auto name = base + L"-" + std::to_wstring(number);
        if (!Exists(name))
            return name;
    }
    return L"";
}

bool WriteAll(HANDLE file, const std::vector<BYTE> &data)
{
    DWORD written = 0;
    return (data.empty() ||
            (data.size() <= MAXDWORD &&
             WriteFile(file, data.data(), static_cast<DWORD>(data.size()), &written, nullptr) &&
             written == data.size())) &&
           FlushFileBuffers(file);
}

// Creates a file that does not exist yet and fills it with data.
bool CreateWith(const std::wstring &path, const std::vector<BYTE> &data)
{
    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return false;
    const bool written = WriteAll(file, data);
    CloseHandle(file);
    if (!written)
        DeleteFileW(path.c_str());
    return written;
}

// Overwrites an existing file's contents through its handle, which keeps it the same file (and so
// keeps hard links and link targets). opened says whether the file was touched at all.
bool Overwrite(const std::wstring &path, const std::vector<BYTE> &data, bool *opened = nullptr)
{
    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (opened)
        *opened = file != INVALID_HANDLE_VALUE;
    if (file == INVALID_HANDLE_VALUE)
        return false;
    LARGE_INTEGER start{};
    const bool written = SetFilePointerEx(file, start, nullptr, FILE_BEGIN) && WriteAll(file, data) &&
                         SetEndOfFile(file) && FlushFileBuffers(file);
    CloseHandle(file);
    return written;
}

bool ReadAll(const std::wstring &path, std::vector<BYTE> &data)
{
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                              nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return false;
    LARGE_INTEGER size{};
    bool ok = GetFileSizeEx(file, &size) && size.QuadPart <= MAXDWORD;
    if (ok)
    {
        data.resize(static_cast<size_t>(size.QuadPart));
        DWORD read = 0;
        ok = data.empty() || (ReadFile(file, data.data(), static_cast<DWORD>(data.size()), &read, nullptr) &&
                              read == data.size());
    }
    CloseHandle(file);
    return ok;
}

bool Matches(const std::wstring &path, const std::vector<BYTE> &data)
{
    std::vector<BYTE> found;
    return ReadAll(path, found) && found == data;
}

std::wstring FileName(const std::wstring &path)
{
    const auto slash = path.find_last_of(L"\\/");
    return slash == std::wstring::npos ? path : path.substr(slash + 1);
}

// Copies previous to a new, checked backup file: beside the destination, else in the user's
// Scratchpad backups folder. Returns its path, or empty when none could be made.
std::wstring MakeBackup(const std::wstring &path, const std::vector<BYTE> &previous)
{
    std::vector<std::wstring> bases{path + L".scratchpad-backup"};
    PWSTR local = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, KF_FLAG_CREATE, nullptr, &local)))
    {
        const std::wstring folder = std::wstring(local) + L"\\Scratchpad\\Backups";
        CoTaskMemFree(local);
        const int created = SHCreateDirectoryExW(nullptr, folder.c_str(), nullptr);
        if (created == ERROR_SUCCESS || created == ERROR_ALREADY_EXISTS || created == ERROR_FILE_EXISTS)
            bases.push_back(folder + L"\\" + FileName(path) + L".scratchpad-backup");
    }
    for (const auto &base : bases)
    {
        const auto backup = UnusedName(base);
        if (backup.empty() || !CreateWith(backup, previous))
            continue;
        if (Matches(backup, previous))
            return backup;
        DeleteFileW(backup.c_str());
    }
    return L"";
}

SafeWriteResult WriteInPlace(const std::wstring &path, const std::vector<BYTE> &data)
{
    SafeWriteResult result{};
    std::vector<BYTE> previous;
    if (!ReadAll(path, previous))
        return result;
    const auto backup = MakeBackup(path, previous);
    if (backup.empty())
        return result;
    bool opened = false;
    if (Overwrite(path, data, &opened) && Matches(path, data))
    {
        DeleteFileW(backup.c_str());
        result.saved = true;
        return result;
    }
    if (!opened)
    {
        // The file refused writing (read-only, in use): nothing changed.
        DeleteFileW(backup.c_str());
        return result;
    }
    // Undo the partial write. If even that fails, the backup is the only copy: keep it.
    if (Overwrite(path, previous) && Matches(path, previous))
        DeleteFileW(backup.c_str());
    else
        result.keptPrevious = backup;
    return result;
}

SafeWriteResult WriteNew(const std::wstring &path, const std::vector<BYTE> &data)
{
    SafeWriteResult result{};
    const auto temporary = UnusedName(path + L".scratchpad-save.tmp");
    const bool staged = !temporary.empty() && CreateWith(temporary, data);
    if (staged)
    {
        if (!Matches(temporary, data) || !MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_WRITE_THROUGH))
        {
            DeleteFileW(temporary.c_str());
            return result;
        }
    }
    else if (!CreateWith(path, data))
        return result;
    if (Matches(path, data))
        result.saved = true;
    else
        DeleteFileW(path.c_str());
    return result;
}
}

SafeWriteResult WriteFileSafely(const std::wstring &path, const std::vector<BYTE> &data)
{
    SafeWriteResult result{};
    if (data.size() > MAXDWORD)
        return result;

    HANDLE existing = CreateFileW(path.c_str(), FILE_READ_ATTRIBUTES,
                                  FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                  OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (existing == INVALID_HANDLE_VALUE)
        return GetLastError() == ERROR_FILE_NOT_FOUND ? WriteNew(path, data) : result;
    BY_HANDLE_FILE_INFORMATION info{};
    const bool identified = GetFileInformationByHandle(existing, &info);
    CloseHandle(existing);
    if (!identified)
        return result;
    // Replacing a link would leave a plain file in its place, so links are written in place.
    if ((info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) || info.nNumberOfLinks > 1)
        return WriteInPlace(path, data);

    const auto temporary = UnusedName(path + L".scratchpad-save.tmp");
    if (temporary.empty() || !CreateWith(temporary, data))
        return WriteInPlace(path, data); // The folder does not allow new files; the file may allow writes.
    if (!Matches(temporary, data))
    {
        DeleteFileW(temporary.c_str());
        return result;
    }

    const auto backup = UnusedName(path + L".scratchpad-backup");
    if (!backup.empty() &&
        ReplaceFileW(path.c_str(), temporary.c_str(), backup.c_str(), REPLACEFILE_IGNORE_MERGE_ERRORS, nullptr, nullptr))
    {
        if (Matches(path, data))
        {
            DeleteFileW(backup.c_str());
            result.saved = true;
        }
        else if (!MoveFileExW(backup.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            result.keptPrevious = backup;
        return result;
    }

    // ReplaceFileW failed. It can leave the previous file under the backup name with nothing at the
    // destination: move it back.
    DeleteFileW(temporary.c_str());
    if (!backup.empty() && !Exists(path) && Exists(backup))
    {
        if (!MoveFileExW(backup.c_str(), path.c_str(), MOVEFILE_WRITE_THROUGH))
            result.keptPrevious = backup;
        return result;
    }
    // The previous file is untouched. The volume may not support replacing; writing in place, with a
    // backup, still saves safely when the file itself is writable.
    return WriteInPlace(path, data);
}
