/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Shared kernel/memory helpers for VI-Radio payload. */
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <sys/types.h>

/* Physical memory access (page walk + direct map) */
int phys_rw_init(pid_t pid);              /* initialises g_dmap, g_cr3 for pid; returns 0 on success */
int phys_rw(uint64_t va, void *buf, size_t len, int wr);  /* read (wr=0) or write (wr=1) via phys map */

/* Logging */
void lg(const char *fmt, ...);            /* writes to g_log and klog */

/* Block mapper dedicated log: appends to /data/vi-radio/block.log */
void blocklog_open(void);                 /* creates/truncates block.log */
void blg(const char *fmt, ...);           /* writes to block.log + fflush */
