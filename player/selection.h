/* Rev 2 menu. Keep the compressed roster above the diagnostic reports.
 * Three textures per player leave queued display lists intact on fast changes. */
enum {
    PORTRAITS = 0x801f2e28,
#if PALETTE_FIGHTERS > 1
    BUFFERS = 0x805a4000,
    ARCHIVE = 0x805f1000,
#else
    BUFFERS = 0x804b0000,
    ARCHIVE = 0x806a0000,
#endif
    STRIDE = 192 * 272,
    READY = 0x8040601c
};

_Static_assert(SELECT_SIZE <= 0x80800000 - ARCHIVE, "Select archive exceeds Expansion Pak");
_Static_assert(BUFFERS + 6 * STRIDE <= ARCHIVE, "Select buffers overlap archive");
#if SELECT_DEMO && PALETTE_FIGHTERS > 1
_Static_assert(REPORT_BASE + FIGHTERS * sizeof(Capture) <= BUFFERS,
               "Select reports overlap textures");
#endif
_Static_assert(sizeof(poses) / sizeof(*poses) == FIGHTERS * 10, "Missing select pose");

typedef unsigned short u16;
typedef u32 (*SelectDraw)(Gfx **, u32, u32, u32);

typedef struct {
    u32 id, start, pose, slot;
} PortraitState;

#define SIDES ((volatile PortraitState *)0x80406020)

static u32 pose_for_tick(u32 elapsed) {
    static const u8 holds[] = {7, 6, 5, 4};
    u32 t = elapsed % 220, cycle = 0;
    while (t >= 10u * holds[cycle]) {
        t -= 10u * holds[cycle++];
    }
    return t / holds[cycle];
}

#if defined(COMBAT_INDEX) && !DEMO && !SELECT_DEMO
/* Long fights can reuse the compressed portrait area. On the next visit,
 * fetch each requested LZ4 block just once, including its input guard.
 * Leave palettes resident and avoid pausing to reload the entire roster. */
enum { REFILL = 0x80406080, BORROWED = 2 };

_Static_assert(FIGHTERS * 10 <= 128, "Portrait mask too small");

static void borrow_portraits(void) {
    WORD(READY) = BORROWED;
    for (u32 i = 0; i < 4; ++i) {
        WORD(REFILL + 4 * i) = ~0u;
    }
}

static void restore_portrait(u32 pose, u8 *input) {
    u32 addr = REFILL + 4 * (pose / 32);
    u32 bit = 1u << (pose % 32);
    if (WORD(READY) == BORROWED && (WORD(addr) & bit)) {
        CALL(0x80000740, u32, u8 *, u32)(SELECT_ROM + poses[pose].offset, input,
                                         (poses[pose].size + 23) & ~15u);
        WORD(addr) &= ~bit;
    }
}
#endif

static u32 selection(Gfx **list, u32 object, u32 vertices, u32 tick, u32 side) {
    SelectDraw draw_side = (SelectDraw)(side ? 0x801b944c : 0x801b7dfc);
    u32 id = BYTE(0x802c8a38 + side);
    if (id >= FIGHTERS) {
        return draw_side(list, object, vertices, tick);
    }
    volatile PortraitState *state = &SIDES[side];
    if (state->id != id || tick < state->start) {
        state->id = id;
        state->start = tick;
    }
    u32 frame = pose_for_tick(tick - state->start);
    u32 pose = id * 10 + frame;
    u32 base = BUFFERS + side * 3 * STRIDE;
    if (state->pose != pose) {
        u32 slot = (state->slot + 1) % 3;
        u8 *input = (u8 *)ARCHIVE + poses[pose].offset;
        u8 *output = (u8 *)base + slot * STRIDE;
#if defined(COMBAT_INDEX) && !DEMO && !SELECT_DEMO
        restore_portrait(pose, input);
#endif
        if (ki_n64_media_lz4(input, poses[pose].size, output, STRIDE) != STRIDE) {
            return draw_side(list, object, vertices, tick);
        }
        CALL(0x80036ca0, void)();
        state->slot = slot;
        state->pose = pose;
    }
    /* Both sides can point to the same descriptor. Substitute only while
       building one list. Gold still handles mirroring, costumes and input. */
    u32 descriptor = PORTRAITS + id * 140;
    volatile u16 *mask = (volatile u16 *)(descriptor + 18);
    u16 saved[17];
    u32 original = WORD(descriptor + 4);
    u32 effect = WORD(descriptor + 136);
    WORD(descriptor + 4) = base + state->slot * STRIDE;
    WORD(descriptor + 136) = 0; /* Fixed-position glints belong to the still. */
    for (u32 i = 0; i < 17; i++) {
        saved[i] = mask[i];
        mask[i] = tiles[id][i];
    }
    u32 result = draw_side(list, object, vertices, tick);
    for (u32 i = 0; i < 17; i++) {
        mask[i] = saved[i];
    }
    WORD(descriptor + 4) = original;
    WORD(descriptor + 136) = effect;
    /* Moving outlines require Gold's full fire and portrait pass. */
    if (WORD(0x802c8a94 + 4 * side) == descriptor) {
        BYTE(0x801ce504) = 1;
        WORD(0x802c9de4) = 370;
        WORD(0x801f3580) = 8;
        BYTE(0x801f35b8) = 8;
        WORD(0x801f3ce4) = 0;
        WORD(0x801f3ce8) = 639;
    }
    return result;
}

#if SELECT_DEMO
/* Use Gold's normal menu setup. Leave the cursor and unlock flags alone.
 * Only the P1 draw sees the test ID, including the hidden Gargos slot. */
static void start_select(void) {
    if (++WORD(0x80406018) == 160) {
        CALL(0x801b0584, u32)(65535);
        CALL(0x801aecb8, u32)(0);
    }
    CALL(0x801ade5c, void)();
}

static void begin_select_demo(void) {
    WORD(0x80406018) = 0;
    WORD(WINNER) = 0;
    for (u32 i = 0; i < FIGHTERS; ++i) {
        volatile Capture *report = (volatile Capture *)REPORT_BASE + i;
        report->magic = report->last = report->count = report->decoded = 0;
    }
    publish(0x4d454e55);
    patch(0x801ad610, JAL(start_select));
}
#endif

static u32 left(Gfx **list, u32 object, u32 vertices, u32 tick) {
#if SELECT_DEMO
    u32 id = WORD(WINNER);
    /* Let Gold finish sliding the first portrait onto the screen. */
    if (!id && tick < 60) {
        u32 result = selection(list, object, vertices, tick, 0);
        SIDES[0].id = ~0u;
        return result;
    }
    if (id < FIGHTERS) {
        u8 saved = BYTE(0x802c8a38);
        BYTE(0x802c8a38) = id;
        u32 result = selection(list, object, vertices, tick, 0);
        BYTE(0x802c8a38) = saved;
        if (SIDES[0].pose / 10 == id) {
            WORD(LAST) = SIDES[0].pose % 10;
            REPORT->last |= 1u << WORD(LAST);
            REPORT->decoded++;
            sample(tick - SIDES[0].start, 0);
            if (REPORT->count == 4 && REPORT->last == 0x3ff) {
                export_capture();
                WORD(WINNER) = id + 1;
            }
        }
        return result;
    }
#endif
    return selection(list, object, vertices, tick, 0);
}

static u32 right(Gfx **list, u32 object, u32 vertices, u32 tick) {
    return selection(list, object, vertices, tick, 1);
}

#ifdef SELECT_PALETTES
/* Gold emits a 256-entry LoadTLUT even for its two short color banks.
 * Redirect just the texture image command of each animated portrait. */
static u32 select_palette(Gfx **list, u32 descriptor, u32 side) {
    Gfx *begin = *list;
    u32 result = ((u32 (*)(Gfx **, u32, u32))0x801b7a18)(list, descriptor, side);
    if (descriptor >= PORTRAITS && descriptor < PORTRAITS + 140 * PALETTE_FIGHTERS &&
        WORD(descriptor + 4) >= BUFFERS && WORD(descriptor + 4) < BUFFERS + 6 * STRIDE) {
        u32 color = BYTE(0x802c8a48 + side);
        if (color < 10 && begin[1].hi == 0xfd100000) {
            u32 id = (descriptor - PORTRAITS) / 140;
            begin[1].lo = ARCHIVE + SELECT_PALETTES + (id * 10 + color) * 512;
        }
    }
    return result;
}
#endif

static void load_selection(void) {
#ifdef ASSET_SWITCH
    /* The retail menu overlay has just been reloaded. */
    if (WORD(RETAIL)) {
        return;
    }
#endif
#ifdef SELECT_PALETTES
    static const u32 calls[] = {0x801b8e04, 0x801b8f30, 0x801b8fe4,
                                0x801b9ec4, 0x801ba13c, 0x801ba1ec};
    for (unsigned i = 0; i < sizeof(calls) / sizeof(*calls); ++i) {
        patch(calls[i], JAL(select_palette));
    }
#endif
    if (!WORD(READY)) {
        CALL(0x80000740, u32, u8 *, u32)(SELECT_ROM, (u8 *)ARCHIVE, SELECT_SIZE);
        WORD(READY) = 1;
    }
    for (u32 side = 0; side < 2; side++) {
        SIDES[side].id = SIDES[side].pose = ~0u;
        SIDES[side].slot = 0;
    }
    WORD(0x801d2b6c) = (u32)left;
    WORD(0x801d2b80) = (u32)right;
}
