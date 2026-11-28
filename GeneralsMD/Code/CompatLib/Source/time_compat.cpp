/* SPDX-License-Identifier: MIT OR GPL-2.0-or-later */
#include "types_compat.h"
#include "time_compat.h"

#include <time.h>

// GeneralsX @feature BenderAI 24/02/2026 Phase 5 macOS timer support (CLOCK_BOOTTIME -> CLOCK_UPTIME)
#ifdef __APPLE__
#include <mach/mach_time.h>
#endif

DWORD timeGetTime(void)
{
  // Boost could be used but is slow
#ifdef __APPLE__
  // macOS: Use mach_absolute_time() for uptime
  static mach_timebase_info_data_t tb = { 0, 0 };
  if (tb.denom == 0) {
    mach_timebase_info(&tb);
  }
  uint64_t elapsed = mach_absolute_time();
  uint64_t nanoseconds = elapsed * tb.numer / tb.denom;
  DWORD diff = (DWORD)(nanoseconds / 1000000);
#elif defined(__linux__)
  // Linux: CLOCK_BOOTTIME is Linux-specific (system uptime)
  struct timespec ts;
  clock_gettime(CLOCK_BOOTTIME, &ts);
  DWORD diff = ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
#else
  // Other POSIX: Use CLOCK_MONOTONIC (fallback for BSD, etc.)
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  DWORD diff = ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
#endif
  return diff;
}

DWORD GetTickCount(void)
{
  return timeGetTime();
}

void Sleep(DWORD ms)
{
  struct timespec ts;
  ts.tv_sec = ms / 1000;
  ts.tv_nsec = (ms % 1000) * 1000000;
  nanosleep(&ts, NULL);
}

void GetLocalTime(SYSTEMTIME* st)
{
	// GeneralsX @bugfix Codex 27/11/2026 Distinguish screenshots taken in the same second.
	struct timespec now{};
	clock_gettime(CLOCK_REALTIME, &now);
	struct tm local{};
	localtime_r(&now.tv_sec, &local);
	st->wYear = local.tm_year + 1900;
	st->wMonth = local.tm_mon + 1;
	st->wDayOfWeek = local.tm_wday;
	st->wDay = local.tm_mday;
	st->wHour = local.tm_hour;
	st->wMinute = local.tm_min;
	st->wSecond = local.tm_sec;
	st->wMilliseconds = now.tv_nsec / 1000000;
}
