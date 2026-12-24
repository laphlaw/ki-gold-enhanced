/* Rev 2 combat textures share the movie workspace and the decompressed
 * portrait buffers. The menu hook drops both caches between fights.
 * The palette bank and move directory remain resident throughout. */
enum {
    CACHE = 0x80406100,
    IDLES = 0x80410000,
#ifdef ASSET_SWITCH
    IDLE_BYTES = (SECOND_SEQUENCE - IDLES) / 2,
#else
    IDLE_BYTES = 0x78000,
#endif
    MOVES_LEFT = 0x80501000,
    STREAM = 0x80556000,
    RAW = STREAM + 32768,
    DIRECTORY = RAW + 32768,
    MOVES_RIGHT = 0x8059c000,
    BLOCK_BYTES = 0x1c000,
    LOCAL_BLOCKS = 3,
    EXTRA_BLOCKS = 9,
    BLOCKS = LOCAL_BLOCKS + EXTRA_BLOCKS,
    ENTRIES = 24
};

_Static_assert(IDLES + 2 * IDLE_BYTES <= MOVES_LEFT, "Idle cache overlap");
_Static_assert(MOVES_LEFT + LOCAL_BLOCKS * BLOCK_BYTES <= STREAM, "Left cache overlap");
_Static_assert(DIRECTORY + INDEX_SIZE <= MOVES_RIGHT, "Combat index overlap");
_Static_assert(MOVES_RIGHT + LOCAL_BLOCKS * BLOCK_BYTES <= ARCHIVE, "Right cache overlap");

_Static_assert(2 * EXTRA_BLOCKS * BLOCK_BYTES <= SELECT_PALETTES, "Moves overlap palettes");

typedef struct {
    u32 offset;
    u16 bytes, length;
} FrameRef;

typedef struct {
    short x, y, w, h, pitch;
    u8 runs[];
} Sprite;

typedef struct {
    u32 groups[256];
    u16 codes[2048];
} Bank;

static void unpack(const u16 *input, const u16 *codes, u8 *dst, u32 length) {
    u32 bits = 0, have = 0;
    while (length--) {
        if (have < 11) {
            bits = (bits << 16) | *input++;
            have += 16;
        }
        u16 entry = codes[(bits >> (have - 11)) & 2047];
        have -= entry >> 8;
        *dst++ = (u8)entry;
    }
}

static void edge(u16 *color, u8 *mask, u32 x, u32 odd, u16 shade, u32 coverage) {
    u8 *alpha = mask + (x ^ (odd * 4));
    if (coverage >= *alpha) {
        color[x ^ (odd * 2)] = shade;
    }
    coverage += *alpha;
    *alpha = coverage >= 255 ? 255 : coverage;
}

static __attribute__((optimize("O3"))) void expand(const Sprite *src, const u16 *palette,
                                                   u16 *pixels, u8 *alpha) {
    const u8 *p = src->runs;
    u32 pitch = src->pitch;
    u32 stride = (pitch + 7) & ~7;
    /* Match the stock renderer's overlapping strips and odd TMEM lines. */
    CALL(0x80002b80, void *, u32)(pixels, 2 * pitch * (src->h + 20));
    CALL(0x80002b80, void *, u32)(alpha, stride * (src->h + 20));
    for (u32 row = src->h; row > 0;) {
        u32 odd = --row & 1;
        u16 *color = pixels + pitch * row;
        u8 *mask = alpha + stride * row;
        const u8 *end = p + *p;
        ++p;
        u32 x = 1;
        while (p < end) {
            u32 flags = *p++;
            x += *p++;
            u32 count = *p++;
            if (flags & 6) {
                edge(color, mask, x - 1, odd, palette[*p >> 1], (flags & 6) << 5);
            }
            while (count >= 4) {
                for (u32 i = 0; i < 4; ++i) {
                    color[(x + i) ^ (odd * 2)] = palette[p[i] >> 1];
                    mask[(x + i) ^ (odd * 4)] = 255;
                }
                count -= 4;
                p += 4;
                x += 4;
            }
            while (count--) {
                color[x ^ (odd * 2)] = palette[*p++ >> 1];
                mask[x ^ (odd * 4)] = 255;
                ++x;
            }
            if (flags & 48) {
                edge(color, mask, x, odd, palette[p[-1] >> 1], (flags & 48) << 2);
            }
        }
    }
}

typedef struct {
    u32 key;
    Body body;
} Texture;

typedef struct {
    u32 count, used;
    Texture textures[ENTRIES];
} Block;

typedef struct {
    Block blocks[BLOCKS + 1]; /* Block zero holds the idle loop. */
    u32 previous, current, cursor;
    Body *active;
    u32 borrowed;
} PoseCache;

_Static_assert(CACHE + 2 * sizeof(PoseCache) <= IDLES, "Cache records overlap textures");
#ifdef ASSET_SWITCH
_Static_assert(CACHE + 2 * sizeof(PoseCache) <= LABELS, "Cache overlaps pause indicators");
_Static_assert(RETAIL_FX + FX_SIZE <= MOVES_LEFT, "Bank overlaps moves");
#endif

static Body *texture(u32 side, const Bank *bank, const FrameRef *ref, u32 key, const u16 *palette,
                     u32 idle) {
    PoseCache *cache = &((PoseCache *)CACHE)[side];
    for (u32 i = 0; i <= BLOCKS; ++i) {
        Block *block = &cache->blocks[i];
        for (u32 j = 0; j < block->count; ++j) {
            if (block->textures[j].key == key) {
                cache->current = i;
                return &block->textures[j].body;
            }
        }
    }
    CALL(0x80000740, u32, u8 *, u32)(BODY_ROM + ref->offset, (u8 *)STREAM, ref->bytes);
    unpack((const u16 *)STREAM, bank->codes, (u8 *)RAW, ref->length);
    const Sprite *src = (const Sprite *)RAW;
    u32 rows = src->h + 20;
    u32 colorBytes = (2 * src->pitch * rows + 15) & ~15;
    u32 maskBytes = (((src->pitch + 7) & ~7) * rows + 15) & ~15;
    u32 size = colorBytes + maskBytes;
    u32 slot = 0;
    u32 base = IDLES + side * IDLE_BYTES;
    Block *block = &cache->blocks[0];
    if (!idle || block->count == ENTRIES || block->used + size > IDLE_BYTES) {
        /* Append without disturbing queued display lists. When the active
         * block fills, recycle only a block unused by the last two draws. */
        slot = cache->cursor;
        block = &cache->blocks[slot];
        if (block->count == ENTRIES || block->used + size > BLOCK_BYTES) {
            do {
                slot = slot % BLOCKS + 1;
            } while (slot == cache->current || slot == cache->previous);
            cache->cursor = slot;
            block = &cache->blocks[slot];
            block->count = block->used = 0;
        }
        if (slot <= LOCAL_BLOCKS) {
            base = (side ? MOVES_RIGHT : MOVES_LEFT) + (slot - 1) * BLOCK_BYTES;
        } else {
            u32 extra = side * EXTRA_BLOCKS + slot - LOCAL_BLOCKS - 1;
            base = ARCHIVE + extra * BLOCK_BYTES;
            if (!cache->borrowed) {
                cache->borrowed = 1;
                borrow_portraits();
            }
        }
    }
    cache->current = slot;
    Texture *entry = &block->textures[block->count++];
    entry->key = key;
    Body *body = &entry->body;
    body->pixels = base + block->used;
    block->used += size;
    body->alpha = body->pixels + colorBytes;
    body->x = src->x;
    body->y = src->y;
    body->w = src->w;
    body->h = src->h;
    body->pitch = src->pitch;

    expand(src, palette, (u16 *)body->pixels, (u8 *)body->alpha);
    CALL(0x80036ca0, void)();
    return body;
}

static void body_draw(Gfx **list, u32 side) {
    u32 id = BYTE(0x8004e98c + side);
    u32 costume = BYTE(0x8004e98e + side);
    u32 group = BYTE(0x8004e992 + side);
    u32 frame = BYTE(0x8004e990 + side);
    Body *body = (Body *)(0x8004cdc0 + side * sizeof(Body));
    volatile BodyState *state = &BODY_STATE[side];
#ifdef ASSET_SWITCH
    if (WORD(RETAIL)) {
        goto stock;
    }
#endif
    if (id >= FIGHTERS || !frame || costume >= 10 || body->mode) {
        goto stock;
    }
    const Bank *bank = &((const Bank *)DIRECTORY)[id];
    u32 offset = bank->groups[group];
    if (!offset) {
        goto stock;
    }
    const u32 *move = (const u32 *)(DIRECTORY + offset);
    /* Gold can hold past the indexed sequence, e.g. Kim Wu's idle
     * requests tick 21 of 20. Keep the last pose until the loop resets. */
    if (frame > move[0]) {
        frame = move[0];
    }
#ifndef GOLD_POSES
#ifdef ASSET_SWITCH
    if (WORD(RETAIL_FRAMES)) {
        const FrameRef *refs = (const FrameRef *)(move + 1);
        frame = 1 + (refs[frame - 1].offset >> 24);
        state->age = 0;
    } else
#endif
        if (id == 0 && group == 55 && frame <= 20) {
        /* Keep the tested contact timing for Jago's heavy punch. */
        static const u8 indices[] = {1, 2, 4, 6, 8, 10, 12, 14, 15, 16, 19};
        frame = indices[pose_for_draw(state, group, frame) - 8];
    } else {
        state->age = 0;
    }
#endif
    const FrameRef *ref = &((const FrameRef *)(move + 1))[frame - 1];
#ifdef ASSET_SWITCH
    FrameRef decoded = *ref;
    decoded.offset = (decoded.offset & 0xffffff) << 4;
    ref = &decoded;
#endif
    /* Offsets are unique across banks and aligned to 16 bytes. */
    u32 key = ref->offset | costume;
    PoseCache *cache = &((PoseCache *)CACHE)[side];
    /* The menu invalidates both keys before it can reuse the movie and
     * portrait memory. Only initialize the cache if a fight actually starts. */
    if (state->key == ~0u) {
        cache->previous = cache->current = 0;
        cache->cursor = 1;
        cache->borrowed = 0;
        for (u32 j = 0; j <= BLOCKS; ++j) {
            cache->blocks[j].count = cache->blocks[j].used = 0;
        }
    }
    u32 last = cache->current;
    if (key != state->key) {
        const u16 *palette = (const u16 *)(ARCHIVE + SELECT_PALETTES + (id * 10 + costume) * 512);
        cache->active = texture(side, bank, ref, key, palette, group == 0);
        state->slot = cache->current;
        state->key = key;
    }
    cache->previous = last;
    const Body *cached = cache->active;
    Body saved = *body;
    body->pixels = cached->pixels;
    body->alpha = cached->alpha;
    body->x = cached->x;
    body->y = cached->y;
    body->w = cached->w;
    body->h = cached->h;
    body->pitch = cached->pitch;
    *(*list)++ = (Gfx){0xe7000000, 0};
    *(*list)++ = (Gfx){0xba000c02, 0};
    CALL(0x8001e37c, Gfx **, u32)(list, side);
    *(*list)++ = (Gfx){0xe7000000, 0};
    *(*list)++ = (Gfx){0xba000c02, 0x2000};
    body->pixels = saved.pixels;
    body->alpha = saved.alpha;
    body->x = saved.x;
    body->y = saved.y;
    body->w = saved.w;
    body->h = saved.h;
    body->pitch = saved.pitch;
    state->last = (id << 16) | (group << 8) | frame;
    return;
stock:
    state->age = 0;
    state->last = ~0u;
    CALL(0x8001e37c, Gfx **, u32)(list, side);
}

static void load_body(void) {
    if (!WORD(BODY_READY)) {
        CALL(0x80000740, u32, u8 *, u32)(COMBAT_INDEX, (u8 *)DIRECTORY, INDEX_SIZE);
        WORD(BODY_READY) = 1;
        patch(0x80021dc4, JAL(body_draw));
    }
    for (u32 i = 0; i < 2; i++) {
        BODY_STATE[i].key = BODY_STATE[i].last = ~0u;
        BODY_STATE[i].slot = BODY_STATE[i].age = 0;
    }
}
