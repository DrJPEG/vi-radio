// VI-Radio daemon: injects the speaker service into SceShellUI (skips it if one already answers on 9110).
// Log: /data/vi-radio/daemon.log
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/stat.h>
#include "vr_inject.h"

static int g_log = -1;
static void L(const char *s) {
    if (g_log < 0) return;
    char buf[256];
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    int n = snprintf(buf, sizeof buf, "[%ld.%03ld] %s\n", (long)ts.tv_sec, ts.tv_nsec / 1000000, s);
    write(g_log, buf, n > (int)sizeof buf ? (int)sizeof buf : n);
}

int main(void) {
    mkdir("/data/vi-radio", 0777);
    mkdir("/data/vi-radio", 0777);
    g_log = open("/data/vi-radio/daemon.log", O_WRONLY | O_CREAT | O_TRUNC, 0666);
    L("VI-Radio daemon v1");
    int r = vr_inject_service(L);
    char m[48];
    snprintf(m, sizeof m, "result %d", r);
    L(m);
    return r < 0 ? 1 : 0;
}
