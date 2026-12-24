/* Rev 2 fighter draw. Only replace the body during list construction.
 * Stock combat, shadows, action scripts and collision boxes keep their data. */
enum { BODY_READY = 0x80406040 };
#ifndef COMBAT_INDEX
enum { BODY = 0x804a0000, COLORS = 0x80520000, SLOT_SIZE = 32768, SCRATCH = 0x80550000 };

_Static_assert(BODY + BODY_SIZE <= COLORS, "Body archive overlaps colors");
_Static_assert(COLORS + 6 * SLOT_SIZE <= SCRATCH, "Too many body buffers");
_Static_assert(SCRATCH + BODY_DMA <= 0x805a4000, "Body DMA too large");
_Static_assert(sizeof(body_poses) / sizeof(body_poses[0]) == 19, "Missing Jago artwork");

#endif

typedef struct {
    u32 pixels, alpha;
    short x, y, w, h, pitch;
    short reserved[3], mode, flags;
} Body;

_Static_assert(sizeof(Body) == 28, "Wrong Gold body stride");

typedef struct {
    u32 key, slot, age, last;
} BodyState;

#define BODY_STATE ((volatile BodyState *)0x80406050)

#ifndef GOLD_POSES
static u32 pose_for_draw(volatile BodyState *state, u32 group, u32 frame) {
    if (group != 55) {
        state->age = 0;
        return group == 0 && frame && frame <= 15 ? frame / 2 : ~0u;
    }
    /* Decoding two fighters can leave fewer draws before impact. Bound
     * wind-up by the source tick, keeping contact and recovery in sync. */
#ifdef COMBAT_INDEX
    static const u8 windup[] = {0, 1, 2, 3, 3, 4, 4, 5, 6, 7, 8, 9, 9, 9, 9, 9, 9, 9, 9, 9};
#else
    static const u8 windup[] = {0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 4, 4, 5, 5, 6, 6, 7, 8, 9, 9};
#endif
    static const u8 recovery[] = {0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 8, 8, 9, 9, 10, 10};
    if (!frame || frame > 20) {
        return ~0u;
    }
    if (frame == 20 || state->age == 21) {
        state->age = 21;
        return 8 + recovery[frame];
    }
    u32 age = state->age;
#ifdef COMBAT_INDEX
    u32 limit = frame <= 4    ? 1
                : frame <= 8  ? 4
                : frame <= 10 ? 6
                : frame <= 12 ? 8
                : frame <= 13 ? 9
                              : 11;
#else
    u32 limit = frame <= 4    ? 3
                : frame <= 8  ? 7
                : frame <= 10 ? 11
                : frame <= 12 ? 13
                : frame <= 13 ? 15
                              : 19;
#endif
    if (age > limit) {
        age = limit;
    }
    state->age = age + 1;
    return 8 + windup[age];
}
#endif

#ifdef COMBAT_INDEX
#include "combat.h"
#else
static void body_draw(Gfx **list, u32 side) {
    u32 group = BYTE(0x8004e992 + side);
    u32 frame = BYTE(0x8004e990 + side);
    u32 costume = BYTE(0x8004e98e + side);
    volatile BodyState *state = &BODY_STATE[side];
    u32 pose = pose_for_draw(state, group, frame);
    Body *body = (Body *)(0x8004cdc0 + side * sizeof(Body));
    if (BYTE(0x8004e98c + side) != 0 || costume >= 8 || pose >= 19 || body->mode != 0) {
        CALL(0x8001e37c, Gfx **, u32)(list, side);
        return;
    }
    const struct BodyPose *src = &body_poses[pose];
    u32 key = pose * 8 + costume;
    if (key != state->key) {
        state->slot = (state->slot + 1) % 3;
        u16 *dest = (u16 *)(COLORS + (side * 3 + state->slot) * SLOT_SIZE);
        const u16 *palette = (const u16 *)(BODY + costume * 256);
        const u8 *indices = (const u8 *)(BODY + src->indices);
        /* Both offsets are 16-byte aligned. Expand four at a time, and
         * leave the other buffers available to queued display lists. */
        for (u32 i = 0; i < src->alpha - src->indices; i += 4) {
            dest[i] = palette[indices[i]];
            dest[i + 1] = palette[indices[i + 1]];
            dest[i + 2] = palette[indices[i + 2]];
            dest[i + 3] = palette[indices[i + 3]];
        }
        CALL(0x80036ca0, void)();
        state->key = key;
    }
    u32 saved[5];
    for (u32 i = 0; i < 5; i++) {
        saved[i] = WORD((u32)body + 4 * i);
    }
    body->pixels = COLORS + (side * 3 + state->slot) * SLOT_SIZE;
    body->alpha = BODY + src->alpha;
    body->x = src->x;
    body->y = src->y;
    body->w = src->w;
    body->h = src->h;
    body->pitch = src->pitch;
    *(*list)++ = (Gfx){0xe7000000, 0};
    *(*list)++ = (Gfx){0xba000c02, 0};
    CALL(0x8001e37c, Gfx **, u32)(list, side);
    *(*list)++ = (Gfx){0xe7000000, 0};
    *(*list)++ = (Gfx){0xba000c02, 0x2000};
    for (u32 i = 0; i < 5; i++) {
        WORD((u32)body + 4 * i) = saved[i];
    }
    state->last = pose;
}

static void load_body(void) {
    if (!WORD(BODY_READY)) {
        CALL(0x80000740, u32, u8 *, u32)(BODY_ROM, (u8 *)SCRATCH, BODY_DMA);
        if (ki_n64_media_lz4((const u8 *)SCRATCH, BODY_BLOCK, (u8 *)BODY, BODY_SIZE) != BODY_SIZE) {
            return;
        }
        CALL(0x80036ca0, void)();
        WORD(BODY_READY) = 1;
        patch(0x80021dc4, JAL(body_draw));
    }
    for (u32 i = 0; i < 2; i++) {
        BODY_STATE[i].key = ~0u;
        BODY_STATE[i].slot = BODY_STATE[i].age = 0;
    }
}
#endif
