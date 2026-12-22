/* VI-Patch radio inject (RADIO-INJECT.md): our songs played by the game's own wave player.
 * v2 (stations per folder + live label): besides RS.target, every sound id set in the bitmap RIBM gets the ring.
 * Installed as slot 0 of the game's wave player vtable (RVA 0xA395598, original GenerateFrame 0x6049F0).
 *   1. run the game's GenerateFrame (it decodes 256 samples per channel into the mixer buffers)
 *   2. if this wave player belongs to the target station (word +0x34 == RS.target), overwrite its channel buffers
 *      with 256 frames of our music from the ring (filled by vi-radio.elf through game memory writes)
 * One 256-frame block per mixer tick (game clock [[0xE7BB860] + 0x1548]); for RS.target only ONE wave player gets it.
 * At every song change of its own (every 3 to 5 minutes) the hidden station runs its old and new song's players side
 * by side for about 1.1 s, both at full voice gain: with the block in both, our music played twice (+4 to +8 dB for a
 * second, console 2026-12-07). The player that has the music keeps it (RIOW) and the new one gets silence, never the
 * game's song. The new one takes over when the old one stops, or after HOLD ticks of overlap in a tick the old one
 * has not had yet (else both would carry that tick: a 5 ms click); not at once, because its voice is silent for its
 * first 20 to 50 ms (a gap when it got the music at its start). Players of other sound ids (RIBM: folder stations,
 * live label hop) get the block as before.
 * Car radio and headphones do not get a player each: a wave player belongs to the station's current song, and one
 * player serves every source tuned to it (console 2026-12-08: car radio and headphones on the hidden station, three
 * get-ins, three get-outs, headphones put on beside the playing car; no second player in any tick). So the song
 * change is the only time two players of RS.target render together.
 * Code pages are execute-only: no constants in memory (K() = immediates), the link fails if anything lands in .rodata.
 */
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned int u32; typedef unsigned long long u64;
typedef short s16;

#define NFR  65536u                 /* ring frames (stereo int16), 1.36 s */
#define BLK  0xC00u               /* block: 256 float L, 256 float R, 256 float mono */
#define RING_BYTES (BLK + NFR * 4u)
#define MAGIC 0x53415249u           /* "IRAS": the payload wrote the state (stock VI-Patch uses "IRAD") */

struct RS {                         /* own block 0xE884140 (RVA), 0x50 bytes */
    u64 mallocfn;                   /* +0x00 payload: game's malloc */
    u64 ring;                       /* +0x08 cave: block (BLK) + NFR frames (int16 stereo) */
    u32 wpos;                       /* +0x10 player: frames written */
    u32 rpos;                       /* +0x14 cave: frames played */
    u32 target;                     /* +0x18 payload: station sound id (station +0x8), 0xFFFF = none */
    u32 clock;                      /* +0x1C cave: last mixer tick */
    float gain;                     /* +0x20 player: volume / 32768 */
    u32 have;                       /* +0x24 unused */
    u32 lock;                       /* +0x28 cave: malloc done once */
    u32 ver;                        /* +0x2C payload: MAGIC */
    u32 calls, hits, under, allocs; /* +0x30 counters */
    u32 flushreq;                   /* +0x40 player: ++ = drop what is queued (next / previous track) */
    u32 flushseen;                  /* +0x44 cave */
    u32 frames;                     /* +0x48 cave: blocks taken from the ring */
    u32 lastch;                     /* +0x4C cave: channels of the last hit */
};

extern struct RS RIST __attribute__((visibility("hidden")));
extern u64 AUDG __attribute__((visibility("hidden")));     /* [0xE7BB860] audio globals, +0x1548 = mixer tick */
extern u64 OUTG __attribute__((visibility("hidden")));     /* [0xDD42B98] +0x28 = mixer channel buffers */
extern u8 GENF(void *wp) __attribute__((visibility("hidden")));
extern const volatile u8 RIBM[] __attribute__((visibility("hidden")));   /* own 0xE882C00: 1024-bit map of extra station sound ids (payload) */
struct RO {                         /* own 0xE882C80 (zero at game start): which wave player of RS.target has the music */
    u32 key;                        /* low half of its address, 0 = none */
    u32 seen;                       /* mixer tick it last rendered in */
    u32 cand, since;                /* another player of the station (the new song) and the tick it was first seen */
    u32 prev, pseen;                /* the player that had it before the hand-over, still playing out, and its last tick */
};
extern volatile struct RO RIOW __attribute__((visibility("hidden")));
#define HOLD 64u                    /* ticks (0.34 s) a new player renders before it takes over from a live old one */

static inline float K(u32 bits) { float f; __asm__("movd %1, %0" : "=x"(f) : "r"(bits)); return f; }

/* Cover worker control block (own block 0xE880010, written by payload via phys_rw) */
#define CW_BASE 0xE880010u
struct CW {
    u8  spawned;        /* +0x00 */
    u8  alive;          /* +0x01 */
    u16 _pad;           /* +0x02 */
    u32 heartbeat;      /* +0x04 */
    u64 pthread_create; /* +0x08 */
    u64 worker_entry;   /* +0x10 */
};
extern volatile struct CW CW __attribute__((visibility("hidden")));

/* One-shot worker spawn stub: called from the inject cave on first hit.
 * Reads pthread_create and worker_entry from CW, spawns the thread, sets spawned=1.
 * Marked noinline to keep the cave under 1024 B (0xE882800..0xE882C00). */
static void __attribute__((noinline)) cw_spawn_once(void) {
    volatile struct CW *c = &CW;
    if (c->spawned) return;
    u64 pc = c->pthread_create;
    if (!pc) return;
    u64 entry = c->worker_entry;
    if (!entry) return;
    u64 tid; ((int (*)(u64*, void*, void*(*)(void*), void*))pc)(&tid, 0, (void*(*)(void*))entry, 0) || (c->spawned = 1);
}

u8 ri_gen(u8 *wp) {
    /* Guard against invalid wave player pointers during game shutdown/teardown.
       A valid wp is a heap address well above the NULL page. Check BEFORE calling GENF. */
    if ((u64)wp < 0x10000) return 0;
    u8 r = GENF(wp);
    volatile struct RS *s = &RIST;
    if (s->ver != MAGIC) return r;

    /* One-shot cover worker spawn (P3-B step 5.2a) */
    cw_spawn_once();

    s->calls++;
    u8 *ring = (u8 *)s->ring;
    if (!ring) {                                            /* first call: the game's malloc gives us the ring, once */
        if (s->mallocfn && !__atomic_exchange_n(&s->lock, 1u, __ATOMIC_ACQ_REL)) {
            void *p = ((void *(*)(u64))s->mallocfn)(RING_BYTES);
            s->allocs++;
            if (p) s->ring = (u64)p;
        }
        return r;
    }
    if (!r) return r;
    u32 id = *(const u16 *)(wp + 0x34);                     /* target, or any station the payload marked: folder stations, */
    if (id != (u16)s->target && !(id < 1024 && (RIBM[id >> 3] >> (id & 7) & 1))) return r;   /* the live label hop */
    u64 g = AUDG, o = OUTG;
    if (!g || !o) return r;
    u64 ob = *(const u64 *)(o + 0x28);
    if (!ob) return r;
    u32 clk = *(const volatile u32 *)(g + 0x1548);
    u32 old = s->clock;
    float *blk = (float *)ring;
    if (clk != old && __atomic_compare_exchange_n(&s->clock, &old, clk, 0, __ATOMIC_ACQ_REL, __ATOMIC_RELAXED)) {
        u32 w = s->wpos, rp = s->rpos;
        if (s->flushreq != s->flushseen) { s->flushseen = s->flushreq; rp = w; }
        u32 avail = w - rp;
        if (avail > NFR) { rp = w; avail = 0; }             /* player restarted / far behind: start fresh */
        float gn = s->gain, half = K(0x3f000000u);
        int ok = avail >= 256;
        if (!ok) gn = K(0);                                 /* nothing queued: silence, never the game's song */
        const s16 *src = (const s16 *)(ring + BLK);
        for (u32 k = 0; k < 256; k++) {
            u32 j = ((rp + k) & (NFR - 1)) * 2;
            float l = (float)src[j] * gn, rr = (float)src[j + 1] * gn;
            blk[k] = l; blk[256 + k] = rr; blk[512 + k] = (l + rr) * half;
        }
        if (ok) { rp += 256; s->frames++; } else s->under++;
        s->rpos = rp;
    }
    int silent = 0;                                         /* a second player of RS.target in this tick */
    if (id == (u16)s->target) {
        volatile struct RO *o = &RIOW;
        u32 key = (u32)(u64)wp, alive = o->key && clk - o->seen <= 1;
        if (key == o->key) {                                /* the one with the music */
            o->seen = clk;
            if (o->prev && clk - o->pseen > 1) o->prev = 0;  /* the old one has stopped */
        } else if (!alive) {                                /* first player, or the one with the music stopped */
            o->key = key; o->seen = clk; o->cand = 0; o->prev = 0;
        } else if (key == o->prev) {                        /* the old one playing out after the hand-over */
            o->pseen = clk; silent = 1;
        } else {                                            /* a new player while the old one still plays */
            if (key != o->cand) { o->cand = key; o->since = clk; }
            if (clk - o->since < HOLD || o->seen == clk) silent = 1;    /* the old one had this tick already */
            else { o->prev = o->key; o->pseen = o->seen; o->key = key; o->seen = clk; o->cand = 0; }
        }
    }
    u32 ch = *(const u16 *)(wp + 0x78);
    if (ch > 8) ch = 8;
    for (u32 i = 0; i < ch; i++) {
        u32 slot = *(const u16 *)(wp + 8 + 2 * i);
        if (slot == 0xFFFF) continue;
        const float *c = blk + (ch == 1 ? 512 : (i & 1) * 256);
        void *out = (void *)(ob + (u64)slot * 0x400);
        u64 n = 256;
        if (silent) __asm__ volatile("rep stosl" : "+D"(out), "+c"(n) : "a"(0) : "memory");
        else __asm__ volatile("rep movsl" : "+D"(out), "+S"(c), "+c"(n) : : "memory");
    }
    s->lastch = ch;
    s->hits++;
    return r;
}
