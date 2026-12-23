/*
  Unit tests for src/core/safe_write.cpp: saving new files, replacing existing ones, links, and
  failures that must leave the previous file intact. Works in a fresh folder under %TEMP% and opens
  no windows: each failed check prints its location and the program exits with a non-zero status.
*/

#include "core/safe_write.h"
#include <cstdio>
#include <string>
#include <vector>

static int g_checks = 0;
static int g_failures = 0;

#define CHECK(condition)                                                                   \
    do                                                                                     \
    {                                                                                      \
        ++g_checks;                                                                        \
        if (!(condition))                                                                  \
        {                                                                                  \
            ++g_failures;                                                                  \
            std::printf("%s:%d: check failed: %s\n", __FILE__, __LINE__, #condition);    \
        }                                                                                  \
    } while (0)

static std::wstring g_folder;

static std::vector<BYTE> Bytes(const char *text)
{
    return std::vector<BYTE>(text, text + std::char_traits<char>::length(text));
}

static std::wstring PathOf(const wchar_t *name)
{
    return g_folder + L"\\" + name;
}

static bool Put(const std::wstring &path, const std::vector<BYTE> &data)
{
    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return false;
    DWORD written = 0;
    const bool ok = data.empty() || WriteFile(file, data.data(), static_cast<DWORD>(data.size()), &written, nullptr);
    CloseHandle(file);
    return ok;
}

static std::vector<BYTE> Get(const std::wstring &path)
{
    std::vector<BYTE> data;
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                              nullptr, OPEN_EXISTING, 0, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return {'?', '?', '?'};
    LARGE_INTEGER size{};
    GetFileSizeEx(file, &size);
    data.resize(static_cast<size_t>(size.QuadPart));
    DWORD read = 0;
    if (!data.empty())
        ReadFile(file, data.data(), static_cast<DWORD>(data.size()), &read, nullptr);
    CloseHandle(file);
    return data;
}

// Files in the test folder, so a check can tell nothing was left behind.
static int CountFiles()
{
    WIN32_FIND_DATAW data{};
    HANDLE search = FindFirstFileW((g_folder + L"\\*").c_str(), &data);
    int count = 0;
    if (search == INVALID_HANDLE_VALUE)
        return 0;
    do
        count += !(data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY);
    while (FindNextFileW(search, &data));
    FindClose(search);
    return count;
}

static void Clean()
{
    WIN32_FIND_DATAW data{};
    HANDLE search = FindFirstFileW((g_folder + L"\\*").c_str(), &data);
    if (search == INVALID_HANDLE_VALUE)
        return;
    do
    {
        if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
            continue;
        const auto path = g_folder + L"\\" + data.cFileName;
        SetFileAttributesW(path.c_str(), FILE_ATTRIBUTE_NORMAL);
        DeleteFileW(path.c_str());
    } while (FindNextFileW(search, &data));
    FindClose(search);
}

static void TestNewFile()
{
    const auto path = PathOf(L"new.txt");
    const auto result = WriteFileSafely(path, Bytes("hello"));
    CHECK(result.saved && result.keptPrevious.empty());
    CHECK(Get(path) == Bytes("hello"));
    CHECK(CountFiles() == 1);
    Clean();
}

static void TestReplaceKeepsMetadata()
{
    const auto path = PathOf(L"existing.txt");
    CHECK(Put(path, Bytes("old contents")));
    SetFileAttributesW(path.c_str(), FILE_ATTRIBUTE_HIDDEN);
    WIN32_FILE_ATTRIBUTE_DATA before{}, after{};
    GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &before);
    Sleep(20);
    const auto result = WriteFileSafely(path, Bytes("new"));
    CHECK(result.saved);
    CHECK(Get(path) == Bytes("new"));
    GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &after);
    CHECK(CompareFileTime(&before.ftCreationTime, &after.ftCreationTime) == 0);
    CHECK((after.dwFileAttributes & FILE_ATTRIBUTE_HIDDEN) != 0);
    CHECK(CountFiles() == 1);
    Clean();
}

static void TestEmptyContents()
{
    const auto path = PathOf(L"empty.txt");
    CHECK(Put(path, Bytes("something")));
    CHECK(WriteFileSafely(path, {}).saved);
    CHECK(Get(path).empty());
    CHECK(CountFiles() == 1);
    Clean();
}

static void TestHardLinkWrittenInPlace()
{
    const auto path = PathOf(L"linked.txt"), link = PathOf(L"other-name.txt");
    CHECK(Put(path, Bytes("shared before")));
    CHECK(CreateHardLinkW(link.c_str(), path.c_str(), nullptr));
    const auto result = WriteFileSafely(path, Bytes("shared after"));
    CHECK(result.saved);
    CHECK(Get(path) == Bytes("shared after"));
    CHECK(Get(link) == Bytes("shared after")); // Still one file under both names.
    CHECK(CountFiles() == 2);                  // The in-place backup was removed.
    Clean();
}

static void TestExistingHelperNamesUntouched()
{
    const auto path = PathOf(L"busy.txt");
    const auto backup = path + L".scratchpad-backup", temporary = path + L".scratchpad-save.tmp";
    CHECK(Put(path, Bytes("v1")));
    CHECK(Put(backup, Bytes("an older kept copy")));
    CHECK(Put(temporary, Bytes("someone's temp")));
    CHECK(WriteFileSafely(path, Bytes("v2")).saved);
    CHECK(Get(path) == Bytes("v2"));
    CHECK(Get(backup) == Bytes("an older kept copy"));
    CHECK(Get(temporary) == Bytes("someone's temp"));
    CHECK(CountFiles() == 3);
    Clean();
}

static void TestReadOnlyLeftIntact()
{
    const auto path = PathOf(L"readonly.txt");
    CHECK(Put(path, Bytes("protected")));
    SetFileAttributesW(path.c_str(), FILE_ATTRIBUTE_READONLY);
    const auto result = WriteFileSafely(path, Bytes("overwritten"));
    CHECK(!result.saved && result.keptPrevious.empty());
    CHECK(Get(path) == Bytes("protected"));
    CHECK(CountFiles() == 1);
    Clean();
}

static void TestLockedFileLeftIntact()
{
    const auto path = PathOf(L"locked.txt");
    CHECK(Put(path, Bytes("in use")));
    HANDLE lock = CreateFileW(path.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    CHECK(lock != INVALID_HANDLE_VALUE);
    const auto result = WriteFileSafely(path, Bytes("changed"));
    CloseHandle(lock);
    CHECK(!result.saved && result.keptPrevious.empty());
    CHECK(Get(path) == Bytes("in use"));
    CHECK(CountFiles() == 1);
    Clean();
}

static void TestMissingFolder()
{
    const auto path = PathOf(L"no-such-folder\\file.txt");
    const auto result = WriteFileSafely(path, Bytes("x"));
    CHECK(!result.saved && result.keptPrevious.empty());
    CHECK(CountFiles() == 0);
}

int main()
{
    wchar_t temp[MAX_PATH]{};
    GetTempPathW(MAX_PATH, temp);
    g_folder = std::wstring(temp) + L"scratchpad-safe-write-" + std::to_wstring(GetCurrentProcessId());
    if (!CreateDirectoryW(g_folder.c_str(), nullptr))
    {
        std::printf("could not create the test folder\n");
        return 1;
    }

    TestNewFile();
    TestReplaceKeepsMetadata();
    TestEmptyContents();
    TestHardLinkWrittenInPlace();
    TestExistingHelperNamesUntouched();
    TestReadOnlyLeftIntact();
    TestLockedFileLeftIntact();
    TestMissingFolder();

    Clean();
    RemoveDirectoryW(g_folder.c_str());
    std::printf("%d checks, %d failed\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
