/*
  How often recovery may snapshot a document while it is being changed. No dependency on windows,
  globals or language strings, so unit tests can reach it.
*/

#pragma once

// Each snapshot copies the whole document out of the editor, writes it, then reads it back to check
// it, so its cost grows with the document. Up to ThrottleFromBytes a snapshot is cheap and one is
// taken at every recovery tick (once a second) while the text changes, as before. Past it, at least
// MillisecondsPerMebibyte per MiB of snapshot must pass between the starts of two snapshots, which
// keeps the work per second of typing about the same as for a 1 MiB document; MaxIntervalMs caps it
// so a crash never loses more than about half a minute of typing. The first change after a quiet
// spell, and every flush before closing or the session ending, are written at once whatever the size.
namespace RecoverySchedule
{
constexpr unsigned long long ThrottleFromBytes = 1024ull * 1024;
constexpr unsigned long long MillisecondsPerMebibyte = 1000;
constexpr unsigned long MaxIntervalMs = 30000;
}

// The shortest time, in milliseconds, between the starts of two snapshots of a document of this many
// UTF-16 characters (GetEditorTextLength). 0 means no limit.
constexpr unsigned long RecoverySnapshotInterval(long long characters)
{
    // Past this many characters the cap applies; checking first keeps the products below from overflowing.
    constexpr unsigned long long capped =
        RecoverySchedule::MaxIntervalMs * (1024ull * 1024) / RecoverySchedule::MillisecondsPerMebibyte / 2;
    if (characters <= 0)
        return 0;
    if (static_cast<unsigned long long>(characters) >= capped)
        return RecoverySchedule::MaxIntervalMs;
    const unsigned long long bytes = static_cast<unsigned long long>(characters) * 2;
    if (bytes <= RecoverySchedule::ThrottleFromBytes)
        return 0;
    return static_cast<unsigned long>(bytes * RecoverySchedule::MillisecondsPerMebibyte / (1024ull * 1024));
}
