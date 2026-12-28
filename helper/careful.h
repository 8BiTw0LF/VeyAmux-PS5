/* Reading another program's memory without taking the console down. From firmware 14 on the code of games from the store is locked by the
 * hypervisor: it can be run, but whoever reads or writes it by its physical address resets the console at once. The console's own way (mdbg)
 * knows that and refuses. The SDK's kernel_proc_copyout and kernel_proc_copyin go on by the physical address when that way refuses, so
 * they may only be used where there is no code, or where the console's own way has just brought something.
 * (That it is so: Pharaoh2k's ps5debug-NG 1.3.5, GPL-3.0, and Bryce4643's Malice Menu.)
 * Copyright (C) 2026 8BiTw0LF. SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>
#include <ps5/kernel.h>
#include <ps5/mdbg.h>

enum { CAREFUL_RUN = 4 };                           /* PROT_EXEC */
static inline int careful_code(pid_t pid, uint64_t at) { const int may = kernel_get_vmem_protection(pid, (intptr_t)at, 1); return may < 0 || (may & CAREFUL_RUN); }
/* 0: read. A read that brought nothing may say yes all the same: the last byte tells */
static inline int careful_by(int own, pid_t pid, uint64_t at, unsigned char *b, size_t size) {
    static const unsigned char marks[2] = { 0xa5, 0x5a };
    for (int i = 0; i < 2; ++i) {
        b[size - 1] = marks[i]; if ((own ? mdbg_copyout(pid, (intptr_t)at, b, size) : kernel_proc_copyout(pid, (intptr_t)at, b, size)) != 0) return -1;
        if (b[size - 1] != marks[i]) return 0;
    }
    return -1;
}
static inline int careful_read(pid_t pid, uint64_t at, void *to, size_t size) {
    if (!size || at + size < at) return -1;
    if (careful_by(1, pid, at, to, size) == 0) return 0;
    for (uint64_t page = at & ~0x3fffull; page < at + size; page += 0x4000) if (careful_code(pid, page)) return -1;
    return careful_by(0, pid, at, to, size);
}
/* at most a page at a time. 0: it says it was written; read it back */
static inline int careful_write(pid_t pid, uint64_t at, const void *from, size_t size) {
    unsigned char now[0x1000]; if (!size || size > sizeof(now)) return -1;
    return careful_read(pid, at, now, size) == 0 && kernel_proc_copyin(pid, from, (intptr_t)at, size) == 0 ? 0 : -1;
}
