#pragma once
#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>
int kernel_dynlib_handle(pid_t, const char *, uint32_t *);
intptr_t kernel_dynlib_dlsym(pid_t, uint32_t, const char *);
uint64_t kernel_get_ucred_authid(pid_t);
int32_t kernel_set_ucred_authid(pid_t, uint64_t);
int kernel_mprotect(pid_t, intptr_t, size_t, int);
int kernel_proc_copyout(pid_t, intptr_t, void *, size_t);
