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
int kernel_get_targetid(uint8_t *); int kernel_set_targetid(uint8_t);
int kernel_get_utokflags(uint8_t *); int kernel_set_utokflags(uint8_t);
int kernel_get_secflags(uint32_t *); int kernel_set_secflags(uint32_t);
int kernel_get_qaflags(uint8_t *); int kernel_set_qaflags(const uint8_t *);
intptr_t kernel_get_proc(pid_t);
int32_t kernel_copyout(intptr_t, void *, size_t);
int kernel_proc_copyin(pid_t, const void *, intptr_t, size_t);
int kernel_get_vmem_protection(pid_t, intptr_t, size_t);
