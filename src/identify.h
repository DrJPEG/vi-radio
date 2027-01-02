/* VI-Radio: firmware-gated game code access.
 *
 * On firmware < 14.00 game code is read through the kernel direct map
 * (phys_rw), exactly as today.  From 14.00 on (and when the firmware is
 * unknown), the console is asked first through mdbg_copyout; the direct
 * map is not used on game code before mdbg has handed out every window.
 * Never fall back from mdbg to the direct map after a refusal.
 *
 * Modeled on leonida-enhanced-edition/src/identify.h (ASK_FW = 0x14000000u,
 * mdbg_copyout never proc_rw/kernel_proc_copyout).
 *
 * The mdbg-vs-direct-map routing and the pid it uses live here (vi_game_read,
 * vi_ask_pid) so the host test can compile the REAL routing logic and prove
 * which reader is called and with which pid.
 */
#ifndef VI_RADIO_IDENTIFY_H
#define VI_RADIO_IDENTIFY_H

#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>

#define VI_ASK_FW   0x14000000u   /* ask mdbg first at this firmware and above (14.00) */
#define VI_ASK_MS   30000         /* ms to keep asking mdbg before refusing */

/* Route: 0 = direct map (phys_rw), 1 = mdbg first (mdbg_copyout).
   Defined in viradio.c; patch_game sets it (and vi_ask_pid) before any
   game code read. */
extern int vi_identify_route;

/* Game pid for the ask route.  Defined in viradio.c; patch_game() sets it
   at its top, BEFORE identification and sig_load read anything, so the ask
   route never depends on g_pid (which game_loop sets only after patch_game
   returns).  On route 0 the pid is not used. */
extern pid_t vi_ask_pid;

/* Readers used by vi_game_read() below.
   mdbg_copyout is the PS5 SDK call (<ps5/mdbg.h> on target, same prototype);
   phys_rw is viradio.c's direct-map reader (static there).  The host test
   defines both as recording stubs before use. */
int mdbg_copyout(pid_t pid, intptr_t addr, void *buf, size_t len);
static int phys_rw(uint64_t va, void *buf, size_t len, int wr);

/* Firmware gate: 1 = ask mdbg before any direct-map read of game code
   (fw unknown or >= 14.00), 0 = direct map is fine (fw < 14.00 known). */
static int vi_ask_first(void) {
    uint32_t fw = kernel_get_fw_version();
    return !fw || fw >= VI_ASK_FW;
}

/* Route-aware read of live game code: the ONLY place the mdbg-vs-direct-map
   decision is made.
     route 1 (fw >= 14.00 or unknown) -> mdbg_copyout(vi_ask_pid, va, buf, len)
     route 0 (fw < 14.00 known)       -> phys_rw(va, buf, len, 0); the direct
                                         map takes no pid.
   Returns 0 on success (all len bytes copied), non-zero on failure. */
static int vi_game_read(uint64_t va, void *buf, size_t len) {
    if (vi_identify_route)
        return mdbg_copyout(vi_ask_pid, (intptr_t)va, buf, len);
    return phys_rw(va, buf, len, 0);
}

#endif /* VI_RADIO_IDENTIFY_H */
