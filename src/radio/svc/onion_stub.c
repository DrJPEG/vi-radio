// OnionHEN shims in-tree: process lookup by name + inject stub (the real Inject_Toolbox lives in OnionHEN).
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/sysctl.h>
#include <sys/user.h>
#include "onion/proc_query.h"

pid_t onion_find_pid(const char *name) {
    int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_PROC, 0};
    size_t sz = 0;
    uint8_t *buf, *p;
    pid_t found = -1;
    if (sysctl(mib, 4, NULL, &sz, NULL, 0) || !(buf = malloc(sz))) return -1;
    if (sysctl(mib, 4, buf, &sz, NULL, 0)) { free(buf); return -1; }
    for (p = buf; p < buf + sz;) {
        struct kinfo_proc *ki = (struct kinfo_proc *)p;
        if (ki->ki_structsize <= 0) break;
        p += ki->ki_structsize;
        if (ki->ki_pid <= 0) continue;
        if (!strcmp(ki->ki_comm, name)) { found = ki->ki_pid; break; }
    }
    free(buf);
    return found;
}

bool Inject_Toolbox(int pid, uint8_t *elf) {
    // speaker/TV path dropped (PLAN §4 inject-mode only): vr_inject_service is only called when tv.txt exists;
    // failing here is the correct behaviour.
    (void)pid; (void)elf;
    return false;
}
