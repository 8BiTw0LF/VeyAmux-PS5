/* for tests/inside_test.c: the registers under the console's names */
#pragma once
#include <stdint.h>
struct reg { int64_t r_r15, r_r14, r_r13, r_r12, r_rbp, r_rbx, r_r11, r_r10, r_r9, r_r8, r_rax, r_rcx, r_rdx, r_rsi, r_rdi, r_orig, r_rip, r_cs, r_flags, r_rsp, r_rest[16]; };   /* (Linux' order) */
