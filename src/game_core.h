#pragma once
#include <stdint.h>
#include <sys/types.h>
/* One game version's core: version identity, the ready gate, and the per-game entry. */
struct game_core {
    const char *version;
    int vid;                  /* a VID_* from version_id.h */
    int (*ready)(void);       /* 0 = recognized but left alone */
    void (*run)(pid_t pid);   /* patch the game and follow it until it closes */
};
