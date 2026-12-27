/* A process's memory by its page tables, for pages the console's own way does not hand over: the code of some games can be run but not read
 * (GTA VI on 14.42), and the call then says yes and brings nothing. Only for a process that is held still: nothing here keeps its pages in place.
 * Copyright (C) 2026 8BiTw0LF. SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>
int raw_get(pid_t pid, uint64_t at, void *to, size_t size);         /* 0, or -1: a page is not there; then nothing is promised about `to` */
int raw_put(pid_t pid, uint64_t at, const void *from, size_t size); /* the same; every page is looked up before the first byte is written */
