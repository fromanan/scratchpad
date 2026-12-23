/*
  Unit tests for src/core/recovery_schedule.h: how long recovery waits between snapshots of a
  document of a given size. Plain C++ with no test framework, and no windows: each failed check
  prints its location and the program exits with a non-zero status.
*/

#include "core/recovery_schedule.h"
#include <climits>
#include <cstdio>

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

constexpr long long MiBChars = 512 * 1024; // 1 MiB of UTF-16

// Small documents: no limit, so a snapshot is taken at every tick, as before throttling.
static void TestSmallDocumentsAreNotThrottled()
{
    CHECK(RecoverySnapshotInterval(-1) == 0);
    CHECK(RecoverySnapshotInterval(0) == 0);
    CHECK(RecoverySnapshotInterval(1) == 0);
    CHECK(RecoverySnapshotInterval(100 * 1024) == 0);
    CHECK(RecoverySnapshotInterval(MiBChars) == 0);
}

// Past 1 MiB, one second per MiB: continuous with the one-second tick at the threshold.
static void TestLargeDocumentsScaleWithSize()
{
    CHECK(RecoverySnapshotInterval(MiBChars + 1) == 1000);
    CHECK(RecoverySnapshotInterval(2 * MiBChars) == 2000);
    CHECK(RecoverySnapshotInterval(5 * MiBChars) == 5000);
    CHECK(RecoverySnapshotInterval(5 * MiBChars + MiBChars / 2) == 5500);
    CHECK(RecoverySnapshotInterval(10 * MiBChars) == 10000);
    CHECK(RecoverySnapshotInterval(29 * MiBChars) == 29000);
}

// The cap: at most 30 seconds, however large, with no overflow at the extremes.
static void TestIntervalIsCapped()
{
    CHECK(RecoverySnapshotInterval(30 * MiBChars - 1) < 30000);
    CHECK(RecoverySnapshotInterval(30 * MiBChars) == 30000);
    CHECK(RecoverySnapshotInterval(100 * MiBChars) == 30000);
    CHECK(RecoverySnapshotInterval(LONG_MAX) == 30000);
    CHECK(RecoverySnapshotInterval(LLONG_MAX) == 30000);
}

// Never shorter for a larger document.
static void TestIntervalNeverShrinks()
{
    unsigned long previous = 0;
    for (long long characters = 0; characters <= 40 * MiBChars; characters += 4099)
    {
        const unsigned long interval = RecoverySnapshotInterval(characters);
        CHECK(interval >= previous);
        CHECK(interval <= RecoverySchedule::MaxIntervalMs);
        previous = interval;
    }
}

static_assert(RecoverySnapshotInterval(MiBChars) == 0, "usable at compile time");

int main()
{
    TestSmallDocumentsAreNotThrottled();
    TestLargeDocumentsScaleWithSize();
    TestIntervalIsCapped();
    TestIntervalNeverShrinks();
    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
