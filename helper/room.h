/* Unused room in a program that runs: every part of it fills whole pages of 16 KiB, so behind the end of its code, and behind the
 * end of its data, the last page is left over. Where that is, the head of the program's own file says; no game is known here.
 * Copyright (C) 2026 8BiTw0LF. SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stddef.h>
#include <stdint.h>

struct room { uint64_t at, size; };                 /* from where the program is loaded */
/* head: the first bytes of eboot.bin (a plain ELF, or one in Sony's wrapping, whose ELF head is readable). 0: both were found */
int room_others(const unsigned char *head, size_t size, struct room *out, int most);     /* behind the parts that are not code, those that only hold what is read first last; how many */
uint64_t room_lowest(const unsigned char *head, size_t size);      /* where the first part wants to lie: 0 in a program that can lie anywhere. The rooms count from there */
int room_find(const unsigned char *head, size_t size, struct room *code, struct room *data);
