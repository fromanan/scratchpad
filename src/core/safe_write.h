/*
  Writing a file so that a failed save never damages the file that was there before.
  No dependency on windows, globals or language strings.
*/

#pragma once
#include <windows.h>
#include <string>
#include <vector>

struct SafeWriteResult
{
    bool saved = false;
    // Set only when the save failed and the previous contents could not be put back at the
    // destination: where they were kept instead.
    std::wstring keptPrevious;
};

// Writes data to path and reads it back to check it.
// - A new or ordinary file: the data goes to a temporary file beside it, which is checked and then
//   swapped in with ReplaceFileW, keeping the file's attributes, times and permissions. The previous
//   file is held as a backup until the destination is checked, and put back if the check fails.
// - A hard link or a reparse point (a symbolic link), or a folder where no temporary file can be
//   created: the file is written in place, after its previous contents are copied to a backup
//   beside it (else under %LOCALAPPDATA%\Scratchpad\Backups); a failed write is undone from it.
// Nothing is written when no backup can be made.
SafeWriteResult WriteFileSafely(const std::wstring &path, const std::vector<BYTE> &data);
