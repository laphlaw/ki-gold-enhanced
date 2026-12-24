/* Diagnostic only. Sample the VI front buffer, then export the samples to
 * volatile SC64 SDRAM above the end of the test ROM. No SD access. */
typedef struct {
    u32 magic, last, decoded, count;
    u32 tick[4], frame[4], vi[4];
    unsigned short image[4][120][160];
} Capture;

#if SELECT_DEMO && PALETTE_FIGHTERS > 1
/* The select diagnostic can reuse the victory decoder's scratch space. */
#define REPORT_BASE 0x80407000
#else
#define REPORT_BASE 0x80500000
#endif
#define REPORT ((volatile Capture *)REPORT_BASE + WORD(WINNER))
#define RESULTS 0xb3800000
#define MAGIC 0x4b490100
#define CART 0xbfff0000

/* Wait for *each* PI I/O transaction, including writes to the key register.
   Gold's audio thread also uses the PI. Serialize the short register sequence
   using the same interrupt primitives as its message queues. */
static void wait_pi(void) {
    while (WORD(0xa4600010) & 3) {
    }
}

static void put(u32 addr, u32 word) {
    wait_pi();
    WORD(addr) = word;
}

static u32 writable(u32 enable) {
    put(CART + 4, 1);
    put(CART + 8, enable);
    put(CART, 'C');
    wait_pi();
    for (unsigned i = 0; i < 1024; ++i) {
        u32 status = WORD(CART);
        if (!(status & 0x80000000)) {
            return (status & 0x40000000) ? ~0u : WORD(CART + 8);
        }
    }
    return ~0u;
}

static void publish(u32 marker) {
    u32 status = ((u32 (*)(void))0x80004a10)();
    put(CART + 16, 0);
    put(CART + 16, 0x5f554e4c);
    put(CART + 16, 0x4f434b5f);
    wait_pi();
    if (WORD(CART + 12) == 0x53437632) {
        u32 old = writable(1);
        if (old <= 1) {
            if (marker >= MAGIC && marker < MAGIC + FIGHTERS) {
                u32 dst = RESULTS + WORD(WINNER) * sizeof(Capture);
                for (unsigned offset = 4; offset < sizeof(Capture); offset += 4) {
                    put(dst + offset, WORD((u32)REPORT + offset));
                }
                put(dst, marker);
            }
            put(RESULTS - 4, marker);
            writable(old);
        }
    }
    CALL(0x80004a30, u32)(status);
}

static void export_capture(void) {
    REPORT->magic = MAGIC + WORD(WINNER);
    publish(REPORT->magic);
}

static void sample(u32 time, u32 duration) {
#if SELECT_DEMO
    const u32 ticks[] = {5, 26, 47, 68};
#else
    const u32 ticks[] = {duration / 6, duration / 2, duration * 5 / 6, duration + 5};
#endif
    u32 n = REPORT->count;
    if (n == 4 || time < ticks[n]) {
        return;
    }
    u32 vi = WORD(0xa4400004) & 0xffffff;
    u32 base = vi >= 0x36a000 ? 0x36a000 : 0x2d4000;
    if (vi < base || vi - base > 0xa00) {
        return;
    }
    volatile unsigned short *fb = (volatile unsigned short *)(0xa0000000 | base);
    for (unsigned y = 0; y < 120; ++y) {
        for (unsigned x = 0; x < 160; ++x) {
            REPORT->image[n][y][x] = fb[y * 4 * 640 + x * 4];
        }
    }
    REPORT->tick[n] = time;
    REPORT->frame[n] = WORD(LAST);
    REPORT->vi[n] = vi;
    REPORT->count = n + 1;
}
