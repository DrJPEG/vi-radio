/* VI-Radio Custom radio: own wheel icon (RADIO-INJECT.md sec. 7). One-shot hook chained in front of the payload names cave
 * at the game's text lookup 0x1F6B340 (runs on the thread that asks for text = a game UI thread, not the audio thread).
 * Pass 1 (IC.req = 1): one 128x128 RGBA image from the game's UI image factory (RVA 0x8EE1900 = RawImage::Create(format 1,
 *   1 mip, &{w 128, h 128}, use 0, heap 0, sync 0)), kept alive (+1 on its count at +8), stored in IC.img. It has no GPU
 *   texture yet (+0x10 = 0): the payload fills its pixels first.
 * Pass 2 (IC.req = 3): starts ONE helper thread (libkernel pthread_create, address from the payload) and returns at once.
 *   The helper calls the image's GetTexture (RVA 0x8EF1290, vtable slot 22) with the UI texture manager (IC.tm). Off the
 *   render thread that call queues the texture and WAITS until the render thread has made it, so it must never run on a
 *   game thread (the render thread may be waiting for that thread): only our own helper thread waits.
 * Game facts from the user's notes and our dump decode; our own code. Code pages are execute-only: no constants in memory.
 *
 * The hook tail replays the 8-byte prologue of the original site (0x1F6B340: 55 48 89 E5 41 57 41 56)
 * and jumps to site+8 (0x1F6B348). This eliminates the NAMES_THUNK cross-blob dependency that caused
 * the crash when tc_ensure() relocated the thunk but the ICON hook's tail was baked to the prefer address.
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

/* Tail function defined in icon_tail.S: replays original prologue and jumps to 0x1F6B348. */
extern void icon_hook_tail(void) __attribute__((noreturn));

static void *icon_worker(void *arg) {
    volatile struct IC *c = &IC;
    (void)arg;
    u64 t = GETTEX(c->img, c->tm);
    c->tex = t;
    __atomic_store_n(&c->done, 3u, __ATOMIC_RELEASE);
    return 0;
}

__attribute__((section(".text.0hook"))) u64 icon_hook(u64 ref, u32 key, u64 a3, u64 a4) {
    /* Save all incoming argument registers (System V AMD64: RDI, RSI, RDX, RCX, R8, R9)
     * before any call that may clobber them (FACTORY, pthread_create). They must be
     * intact when we resume the original function at 0x1F6B348 via icon_hook_tail. */
    u64 saved_rdi, saved_rsi, saved_rdx, saved_rcx, saved_r8, saved_r9;
    asm volatile("mov %%rdi, %0\n\t"
                 "mov %%rsi, %1\n\t"
                 "mov %%rdx, %2\n\t"
                 "mov %%rcx, %3\n\t"
                 "mov %%r8, %4\n\t"
                 "mov %%r9, %5\n\t"
                 : "=r"(saved_rdi), "=r"(saved_rsi), "=r"(saved_rdx), "=r"(saved_rcx), "=r"(saved_r8), "=r"(saved_r9)
                 : : "memory");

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

    /* Restore argument registers before tail call to icon_hook_tail.
     * The original function at 0x1F6B348 expects args in RDI, RSI, RDX, RCX, R8, R9. */
    asm volatile("mov %0, %%rdi\n\t"
                 "mov %1, %%rsi\n\t"
                 "mov %2, %%rdx\n\t"
                 "mov %3, %%rcx\n\t"
                 "mov %4, %%r8\n\t"
                 "mov %5, %%r9\n\t"
                 : : "r"(saved_rdi), "r"(saved_rsi), "r"(saved_rdx), "r"(saved_rcx), "r"(saved_r8), "r"(saved_r9)
                 : "rdi", "rsi", "rdx", "rcx", "r8", "r9", "memory");

    /* Tail-call the naked thunk: compiler emits epilogue (restore callee-saved regs) then CALL.
     * The thunk replays the original prologue and jumps to site+8. Extra return address on stack
     * is harmless: original function returns to after the call, then icon_hook returns to game. */
    icon_hook_tail();
    __builtin_unreachable();
}
