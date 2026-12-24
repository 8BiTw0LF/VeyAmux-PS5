// VeyAmux for PS5 - functions a core may ask for that the console has not, with the plainest answer that is true.
// Copyright (C) 2026 8BiTw0LF. SPDX-License-Identifier: GPL-3.0-or-later
#include <cerrno>
#include <cstdlib>
#include <cstring>

extern "C" {
// what kind a character is (isalpha and the like), as the console's headers have the cores ask it
unsigned long ps5____runetype_l(int c, void *locale); const void *ps5___runes_for_locale(void *locale, int *limit);
int ps5____tolower_l(int c, void *locale); int ps5____toupper_l(int c, void *locale);
unsigned long ps5_core_runetype(int c) { return ps5____runetype_l(c, nullptr); }
int ps5_core_tolower(int c) { return ps5____tolower_l(c, nullptr); }
int ps5_core_toupper(int c) { return ps5____toupper_l(c, nullptr); }
const void *ps5_core_runes() { return ps5___runes_for_locale(nullptr, nullptr); }
void vey_core_leave(const char *how);                                   // app/retro.cpp: ends the game, not VeyAmux
[[noreturn]] void ps5_core_exit(int) { vey_core_leave("exit"); std::exit(1); }
[[noreturn]] void ps5_core_abort() { vey_core_leave("abort"); std::abort(); }
// (malloc here is the title's: the console's own strdup would take the block from its small private heap)
char *ps5_core_strdup(const char *text) { const size_t n = std::strlen(text) + 1; char *copy = static_cast<char *>(std::malloc(n)); return copy ? static_cast<char *>(std::memcpy(copy, text, n)) : nullptr; }
int ps5_core_posix_fadvise(int, long, long, int) { return 0; }          // advice only
int ps5_core_pthread_cancel(void *) { return ENOSYS; }
int ps5_core_system(const char *) { errno = ENOSYS; return -1; }        // no programs to run
long ps5_core_pathconf(const char *, int) { return 1024; }        // (asked for the longest path only)
int ps5_core_shm_open(const char *, int, int) { errno = ENOSYS; return -1; }
int ps5_core_shm_unlink(const char *) { errno = ENOSYS; return -1; }
}
