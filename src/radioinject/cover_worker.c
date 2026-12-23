/* VI-Radio cover worker (P3-B step 5.2b): a long-lived worker thread spawned once from the
 * wave-player inject cave. On request, builds a 128x128 cover image+texture off the game's
 * UI thread using RawImage::Create + GetTexture, and publishes via the unchanged iconpick
 * site 0x2402FB0; folder switching worked. NO write to 0x1F6B340 and NO install/use of the 0x8F6AE70 blob.
 *
 * Request block layout (at CW_REQ_BASE = 0xE885000):
 *   u8  req            +0x00  -- payload: 0=idle, 1=create+fill (pass A), 2=gettexture (pass B)
 *   u8  done           +0x01  -- worker: 0=pending, 1=filled (pass A done), 2=texture done, 3=failed
 *   u16 folder         +0x02  -- payload: folder index (0..FIC_MAX-1)
 *   u32 _pad           +0x04  -- alignment
 *   u64 factory_addr   +0x08  -- payload: RawImage::Create (0x8EE1900 + base)
 *   u64 gettex_addr    +0x10  -- payload: GetTexture (0x8EF1290 + base)
 *   u64 tm             +0x18  -- payload: UI texture manager (from ic_tm)
 *   u64 img            +0x20  -- worker: result image (set on pass A)
 *   u64 tex            +0x28  -- worker: result texture (set on pass B)
 *   u8  pixels[65536]  +0x30  -- payload: 128x128 RGBA pixel data (512 bytes/row)
 *
 * Two-pass protocol (mirrors legacy sequencing with cache coherency fix):
 *   Pass A (req=1): Worker calls RawImage::Create, fills pixels, does x86-64 cache flush (clflushopt)
 *                   + full barrier (sfence), stores img, sets done=1. Does NOT call GetTexture.
 *   Payload waits one 250ms tick after seeing done=1, then writes req=2.
 *   Pass B (req=2): Worker calls GetTexture(img, tm), stores tex, sets done=2 (or 3 on failure).
 *
 * Control block for spawn (at CW_BASE = 0xE880010) extended with sleep_fn at +0x18. */
typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef unsigned long long u64;

#define CW_BASE 0xE880010u
#define CW_REQ_BASE 0xE885000u

/* Spawn control block (5.2a + 5.2b fix: sleep_fn at +0x18) */
struct CW {
    u8  spawned;        /* +0x00 */
    u8  alive;          /* +0x01 */
    u16 _pad;           /* +0x02 */
    u32 heartbeat;      /* +0x04 */
    u64 pthread_create; /* +0x08 */
    u64 worker_entry;   /* +0x10 */
    u64 sleep_fn;       /* +0x18 -- usleep/nanosleep/sceKernelUsleep from libkernel */
    u64 _reserved;      /* +0x20 -- pad to 40 bytes total */
};
_Static_assert(sizeof(struct CW) == 40, "struct CW must be exactly 40 bytes");
extern volatile struct CW CW __attribute__((visibility("hidden")));

/* Cover build request block (5.2b) */
struct CW_REQ {
    u8  req;            /* +0x00 */
    u8  done;           /* +0x01 */
    u16 folder;         /* +0x02 */
    u32 _pad;           /* +0x04 */
    u64 factory_addr;   /* +0x08 */
    u64 gettex_addr;    /* +0x10 */
    u64 tm;             /* +0x18 */
    u64 img;            /* +0x20 */
    u64 tex;            /* +0x28 */
    u8  pixels[128 * 128 * 4]; /* +0x30 -- 128x128 RGBA = 65536 bytes */
};
_Static_assert(sizeof(struct CW_REQ) == 0x30 + 128 * 128 * 4, "struct CW_REQ size mismatch");
extern volatile struct CW_REQ CW_REQ __attribute__((visibility("hidden")));

/* Game function pointers (resolved by payload, written to request block) */
typedef u64 (*factory_fn)(u64, u64, u64*, u64, u64, u64);  /* RawImage::Create */
typedef u64 (*gettex_fn)(u64, u64);                         /* GetTexture */
typedef int (*sleep_fn_t)(unsigned int);                    /* usleep-compatible: sleep us */

/* Image descriptor structure (matches game's RawImage layout at img+0x38) */
struct ImgDesc {
    u32 w, h;
    u64 pitch, size, data;
};

/* Worker entry: polls CW_REQ and builds covers on request (two-pass protocol).
 * Never returns (infinite loop) -> noreturn eliminates callee-saved prologue. */
__attribute__((noreturn)) static void worker_entry(void) {
    volatile struct CW *c = &CW;
    volatile struct CW_REQ *r = &CW_REQ;

    c->alive = 1;
    c->heartbeat = 1;

    /* Resolve sleep function from control block */
    sleep_fn_t sleep_fn = (sleep_fn_t)c->sleep_fn;

    for (;;) {
        /* Poll for request using atomic exchange to claim it */
        u8 req = __atomic_exchange_n((volatile u8 *)&r->req, 0u, __ATOMIC_ACQ_REL);
        if (req == 1 || req == 2) {
            /* Request claimed, clear done */
            __atomic_store_n((volatile u8 *)&r->done, 0u, __ATOMIC_RELEASE);

            u16 folder = r->folder;
            u64 factory_addr = r->factory_addr;
            u64 gettex_addr = r->gettex_addr;
            u64 tm = r->tm;
            u8 *pixels = (u8 *)r->pixels;

            u64 img = r->img;  /* Preserve img across passes (pass A sets it) */
            u64 tex = 0;
            int failed = 0;

            if (factory_addr && gettex_addr && tm && pixels) {
                factory_fn factory = (factory_fn)factory_addr;
                gettex_fn gettex = (gettex_fn)gettex_addr;

                if (req == 1) {
                    /* ====== PASS A: Create image + fill pixels + cache flush ====== */
                    /* RawImage::Create(1, 1, &desc{128,128}, 0, 0, 0) */
                    u64 desc = (0x80ull << 32) | 0x80ull;  /* {u32 w=128, u32 h=128} */
                    img = factory(1, 1, &desc, 0, 0, 0);

                    if (img) {
                        /* Bump refcount at img+8 (mirror icon.c: u32 at img+8) */
                        __atomic_add_fetch((volatile u32 *)(img + 8), 1u, __ATOMIC_ACQ_REL);

                        /* Fill pixel buffer: read image descriptor at img+0x38 (legacy path) */
                        u64 dp = *(volatile u64 *)(img + 0x38);
                        struct ImgDesc *d = (struct ImgDesc *)dp;

                        if (!dp || d->w != 0x80 || d->h != 0x80 || d->pitch < 0x200 || d->pitch > 0x2000 || d->size < d->pitch * 128 || !d->data) {
                            failed = 1;
                        } else {
                            /* Copy 128 rows of 512 bytes (RGBA) from payload buffer to image */
                            for (int row = 0; row < 128; row++) {
                                u64 dst = d->data + (u64)row * d->pitch;
                                u64 src = (u64)pixels + (u64)row * 512;
                                /* Byte copy - worker runs in game process, no libc */
                                for (int i = 0; i < 512; i++) {
                                    *(volatile u8 *)(dst + i) = *(const volatile u8 *)(src + i);
                                }
                            }

                            /* Cache coherency fix: write back pixel buffer so GPU upload sees committed pixels.
                             * Legacy path used phys_rw (kernel direct map, uncached) which is inherently coherent.
                             * Here we use plain CPU stores, so we must explicitly write back (clflushopt + sfence).
                             * sfence orders the flushes; x86 TSO ensures the following done=1 store isn't reordered before.
                             * pitch*128 is always a multiple of 64 (128=2*64), so line count = pitch*2 exactly. */
                            {
                                u64 pitch = d->pitch;
                                u64 data = d->data;
                                u64 lines = pitch * 2;  /* (pitch*128)/64 = pitch*2 */
                                u64 addr = data & ~63ull;  /* align start down to cache line */
                                for (u64 i = 0; i < lines; i++) {
                                    asm volatile ("clflushopt (%0)" : : "r" (addr) : "memory");
                                    addr += 64;
                                }
                                asm volatile ("sfence" : : : "memory");
                            }

                            if (!failed) {
                                /* Pass A complete: image created and pixels committed. Store img, signal filled. */
                                r->img = img;
                                __atomic_store_n((volatile u8 *)&r->done, 1u, __ATOMIC_RELEASE);
                                /* Do NOT call GetTexture here -- payload will issue req=2 after a tick. */
                            }
                        }
                    } else {
                        failed = 1;
                    }

                    if (failed) {
                        __atomic_store_n((volatile u8 *)&r->done, 3u, __ATOMIC_RELEASE);
                    }

                } else if (req == 2) {
                    /* ====== PASS B: GetTexture on settled image ====== */
                    if (!img) {
                        failed = 1;  /* No image from pass A */
                    } else {
                        /* Call GetTexture(img, tm) -- one-shot upload, must run after pixels are committed */
                        tex = gettex(img, tm);
                        if (!tex) failed = 1;
                    }

                    r->tex = tex;
                    __atomic_store_n((volatile u8 *)&r->done, failed ? 3u : 2u, __ATOMIC_RELEASE);
                }
            } else {
                failed = 1;
                __atomic_store_n((volatile u8 *)&r->done, 3u, __ATOMIC_RELEASE);
            }
        }

        /* Heartbeat */
        c->heartbeat++;

        /* Sleep ~2 ms between polls to avoid pegging a core (spin loop fix) */
        if (sleep_fn) {
            sleep_fn(2000);  /* 2000 us = 2 ms */
        }
    }
}

/* Exported symbol for the payload to find the entry address */
__attribute__((visibility("hidden"))) void cw_worker_entry(void) {
    worker_entry();
}

/* Control block placed at cave base (0xE880010) via .cw_control section */
__attribute__((section(".cw_control"), visibility("hidden"))) volatile struct CW CW = {0};

/* Request block placed at CW_REQ_BASE (0xE885000) via .cw_req section */
__attribute__((section(".cw_req"), visibility("hidden"))) volatile struct CW_REQ CW_REQ = {0};
