#ifndef ONION_PROC_DMAP_H
#define ONION_PROC_DMAP_H

#include <ps5/kernel.h>
#include <sys/types.h>

static inline int onion_proc_copyout(pid_t pid, uint64_t va, void *dst, size_t n) {
    return kernel_proc_copyout(pid, (intptr_t)va, dst, n);
}

static inline int onion_proc_copyin(pid_t pid, uint64_t va, const void *src, size_t n) {
    return kernel_proc_copyin(pid, src, (intptr_t)va, n);
}

#endif