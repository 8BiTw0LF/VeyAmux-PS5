#pragma once
#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>
int kernel_dynlib_handle(pid_t, const char *, uint32_t *);
intptr_t kernel_dynlib_dlsym(pid_t, uint32_t, const char *);
int kernel_proc_copyout(pid_t, intptr_t, void *, size_t);
int kernel_proc_copyin(pid_t, const void *, intptr_t, size_t);
int kernel_get_vmem_protection(pid_t, intptr_t, size_t);
int kernel_mprotect(pid_t, intptr_t, size_t, int);
uint32_t kernel_get_fw_version(void);
intptr_t kernel_get_proc(pid_t);
int32_t kernel_copyout(intptr_t, void *, size_t);
int32_t kernel_copyin(const void *, intptr_t, size_t);
extern const long KERNEL_OFFSET_VMSPACE_VM_PMAP, KERNEL_OFFSET_PROC_P_VMSPACE;
intptr_t base_of(void);                             /* (tests/more_test.c) */
#define KERNEL_ADDRESS_DATA_BASE base_of()
