/* VI-Radio Custom radio: own wheel icon (RADIO-INJECT.md sec. 7). The .text.0entry entry thunk (icon_tail.S:icon_hook) is self-contained:
 * it saves the args, calls the C body (icon_body), restores the args, replays the original prologue, and JMPs directly to the game's
 * text lookup 0x1F6B348 (site 0x1F6B340 + 8); the thunk resumes the game's text-lookup function in place (no separate names cave in
 * the chain). The lookup runs on the thread that asks for text = a game UI thread, not the audio thread.
 * Pass 1 (IC.req = 1): one 128x128 RGBA image from the game's UI image factory (RVA 0x8EE1900 = RawImage::Create(format 1,
 *   1 mip, &{w 128, h 128}, use 0, heap 0, sync 0)), kept alive (+1 on its count at +8), stored in IC.img. It has no GPU
 *   texture yet (+0x10 = 0): the payload fills its pixels first.
 * Pass 2 (IC.req = 3): starts ONE helper thread (libkernel pthread_create, address from the payload) and returns at once.
 *   The helper calls the image's GetTexture (RVA 0x8EF1290, vtable slot 22) with the UI texture manager (IC.tm). Off the
 *   render thread that call queues the texture and WAITS until the render thread has made it, so it must never run on a
 *   game thread (the render thread may be waiting for that thread): only our own helper thread waits.
 * Game facts from the user's notes and our own dump decode; our own code. Code pages are execute-only: no constants in memory.
 *
 * The ENTRY THUNK (icon_tail.S:icon_hook in .text.0entry) owns ALL argument register preservation and the tail transfer.
 * It saves RDI,RSI,RDX,RCX,R8,R9, calls this C function (icon_body), restores the args, replays the original
 * 8-byte prologue (push rbp; mov rbp,rsp; push r15; push r14), and JMPs to 0x1F6B348.
 * This C body is a plain function that RETURNS NORMALLY.
 */
typedef unsigned int u32; typedef unsigned long long u64;

struct IC {                         /* own block 0xE884190 (RVA), 0x28 bytes (0xE8841B8 = RI_BLANK_ST) */
    u32 req;                        /* +0x00 payload: 1 = make the image, 3 = make its texture; hook: 2 / 4 = taken */
    u32 done;                       /* +0x04 hook: 1 = image made, 2 = helper started, 4 = helper start failed; helper: 3 */
    u64 img;                        /* +0x08 hook: the image (0 = factory failed) */
    u64 tm;                         /* +0x10 payload: the UI texture manager */
    u64 pcreate;                    /* +0x18 payload: libkernel pthread_create */
    u64 tex;                        /* +0x20 helper: GetTexture result (0 = failed) */
};
extern struct IC IC __attribute__((visibility("hidden")));
extern u64 FACTORY(u64 a, u64 b, u64 *desc, u64 c, u64 d, u64 e) __attribute__((visibility("hidden")));
extern u64 GETTEX(u64 img, u64 tm) __attribute__((visibility("hidden")));

/* Helper thread entry (plain C, called via pthread_create from icon_body). */
static void *icon_worker(void *arg) {
    volatile struct IC *c = &IC;
    (void)arg;
    u64 t = GETTEX(c->img, c->tm);
    c->tex = t;
    __atomic_store_n(&c->done, 3u, __ATOMIC_RELEASE);
    return 0;
}

static void icon_body_work(u64 ref, u32 key, u64 a3, u64 a4) {
    (void)ref; (void)key; (void)a3; (void)a4;
    volatile struct IC *c = &IC;
    u32 r = c->req;
    if (r == 1 && __atomic_exchange_n(&c->req, 2u, __ATOMIC_ACQ_REL) == 1) {
        u64 desc = (0x80ull << 32) | 0x80ull;                  /* {u32 w = 128, u32 h = 128} */
        u64 img = FACTORY(1, 1, &desc, 0, 0, 0);
        if (img) __atomic_add_fetch((volatile u32 *)(img + 8), 1u, __ATOMIC_ACQ_REL);   /* ours: never released */
        c->img = img;
        c->done = 1;
    } else if (r == 3 && __atomic_exchange_n(&c->req, 4u, __ATOMIC_ACQ_REL) == 3) {
        u64 tid = 0;
        int (*pc)(u64 *, void *, void *(*)(void *), void *) = (int (*)(u64 *, void *, void *(*)(void *), void *))c->pcreate;
        int rc = (c->img && c->tm && pc) ? pc(&tid, 0, icon_worker, 0) : -1;
        if (c->done != 3) c->done = rc ? 4u : 2u;               /* the helper may already be done */
    }
}

/* Plain C function, returns normally. The thunk in icon_tail.S handles all arg save/restore and tail jump. */
__attribute__((section(".text.0hook"))) u64 icon_body(u64 ref, u32 key, u64 a3, u64 a4) {
    icon_body_work(ref, key, a3, a4);
    return 0;  /* return value ignored by thunk; kept for consistent signature */
}
