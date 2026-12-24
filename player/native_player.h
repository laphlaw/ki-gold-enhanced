#ifdef HYBRID_COLORS
typedef unsigned short Pixel;
#else
#include "native_movie.h"
#endif

enum {
    BOOK = 0x80430000,
    INPUT = 0x80410000,
    INDICES = 0x80429000,
    RENDERED = 0x80406070,
    SKIPPED = 0x80406074,
    MAX_TIME = 0x80406078,
    COST = 0x8040607c
};

static inline u32 cycles(void) {
    u32 x;
    __asm__ volatile("mfc0 %0,$9" : "=r"(x));
    return x;
}

static void fetch(u32 offset, u32 address, u32 size) {
    CALL(0x80000740, u32, u32, u32)(offset, address, (size + 15) & ~15);
}

struct ProfileFrame {
    u32 rom, size;
};

enum { CLOCK_START = 0x80406090 };

_Static_assert(MOVIE_INDEX_SIZE <= 0xd000, "profile index overlaps frames");

static int is_profile(u32 id) { return id >= 22 && id < 32; }
#ifdef CINEMA
#include "cinema.h"
#endif
static void prepare(u32 id) {

    if (is_profile(id))
        fetch(tables[id].rom, BOOK, tables[id].size);
#ifndef HYBRID_COLORS
    else {
        fetch(tables[id].rom, BOOK, tables[id].size);
        fill_colors();
    }
#endif
}

enum {
    LEFT_PAGES = 0x8045c000,
    RIGHT_POSES = 0x804e6000,
    LEFT_BYTES = 344 * 132 * 2,
    RIGHT_BYTES = 192 * 240 * 2
};

_Static_assert(LEFT_PAGES + 3 * LEFT_BYTES <= 0x804a0000 &&
                   RIGHT_POSES + 10 * RIGHT_BYTES <= 0x805f1000,
               "profile buffers");

static void profile_cache(u32 id, Pixel *preview) {
    static const u8 left[] = {40,34,37,45,35,30,45,22,31,35};
    static const u8 top[] = {22,22,30,30,10,32,25,32,8,8};
    u32 i = id - 22;
    // Profile playback borrows the select scratch textures. Refill both on return.
    if (!preview) WORD(0x80406028) = WORD(0x80406038) = ~0u;
    const u8 *archive = (const u8 *)0x805f1000;
    const Pixel *palette = (const Pixel *)(archive + SELECT_PALETTES + i * 10 * 512);
    for (u32 frame = 0; frame < (preview ? 1u : 10u); frame++) {
        u32 pose = i * 10 + frame;
        u8 *image = (u8 *)INPUT;
        if (ki_n64_media_lz4(archive + poses[pose].offset, poses[pose].size, image, 192 * 272) != 192 * 272)
            return;
        Pixel *out = preview ? preview + 128 : (Pixel *)(RIGHT_POSES + frame * RIGHT_BYTES);
        for (u32 y = 0; y < 240; y++) {
            const u8 *row = image + 192 * (top[i] + y);
            for (u32 x = 0; x < 192; x++) {
                u32 u = x + left[i] - 56;
                if (i == 7) u = 191 - u;
                out[x] = u < 192 ? palette[row[u]] : 0;
            }
            out += preview ? 320 : 192;
        }
    }
    for (u32 k = 0; k < (preview ? 1u : 3u); k++) {
        u32 index = i * 3 + k;
        u32 bytes = LEFT_BYTES;
        u32 dst = LEFT_PAGES + k * LEFT_BYTES;
        if (preview) {
            dst = 0x80440000;
        }
        fetch(portraits[index].rom, INPUT, portraits[index].size);
        u8 *tones = (u8 *)(dst + bytes / 2);
        ki_n64_media_lz4((u8 *)INPUT, portraits[index].size, tones, bytes / 2);
        for (u32 n = 0; n < bytes / 2; ++n) {
            u32 v = tones[n];
            ((Pixel *)dst)[n] = ((v & 31) * 2114) | (v >> 5);
        }
        if (preview) {
            for (u32 y = 0; y < 66; y++)
                for (u32 x = 0; x < 172; x++) {
                    Pixel c = ((Pixel *)dst)[y * 688 + 2*x];
                    if (c & 1) preview[(y+155)*320 + x+14] = c;
                }
        }
    }
    if (!preview) {
        CALL(0x80036ca0, void)();
    }
}

static void region(Gfx **list, u32 pixels, u32 x, u32 y, u32 w, u32 h, u32 rows, u32 native) {
    Gfx *p = *list;
    u32 line = (w / 4) << 9;
    for (u32 row = 0; row < h; row += rows) {
        u32 n = h - row < rows ? h - row : rows;
        u32 size = ((w - 1) << 14) | ((n - 1) << 2);
        EMIT(0xfd100000 | (w - 1), pixels + row * w * 2);
        EMIT(0xf5100000 | line, 0x07000000);
        EMIT(0xe6000000, 0);
        EMIT(0xf4000000, 0x07000000 | size);
        EMIT(0xe7000000, 0);
        EMIT(0xf5100000 | line, 0x00080200);
        EMIT(0xf2000000, size);
        EMIT(0xe4000000 | ((x + w) << (15-native)) | ((row + y + n) << (3-native)), (x << (15-native)) | ((row + y) << (3-native)));
        EMIT(0xb3000000, 0);
        EMIT(0xb2000000, native ? 0x04000400 : 0x02000200);
        EMIT(0xe7000000, 0);
    }
    *list = p;
}

static void profile_blit(Gfx **list, u32 time, u32 duration) {
    u32 page = time < duration / 3 ? 0 : time < duration * 2 / 3 ? 1 : 2;
    Gfx *p = *list;
    EMIT(0xe7000000, 0);
    EMIT(0xba001402, 0x00300000);
    EMIT(0xb900031d, 0);
    EMIT(0xf7000000, 0x00010001);
    EMIT(0xf6000000 | (639 << 14) | (479 << 2), 0);
    *list = p;
    blit_rows(list, 0, 0, 0, 0, 0);
    region(list, WORD(TEXTURE), 18, 28, 160, 120, 12, 0);
    p = *list;
    EMIT(0xf9000000, 0x80);
    EMIT(0xb9000002, 1);
    *list = p;
    region(list, RIGHT_POSES + (time / 6 % 10) * RIGHT_BYTES, 128, 0, 192, 240, 10, 0);
    region(list, LEFT_PAGES + page * LEFT_BYTES, 28, 310, 344, 132, 5, 1);
    p = *list;
    EMIT(0xb9000002, 0);
    EMIT(0xf9000000, 0);
    EMIT(0xf5100000, 0x07000000);
    *list = p;
}

#ifdef HYBRID_COLORS
#include "hybrid.h"
#endif
static void native_frame(u32 id, u32 i, Pixel *dest, u32 elapsed) {
    MovieFrame f = frames[clips[id].first + i];
    u32 size = f.size & 0xffffff;
    if (is_profile(id)) {
        int preview = (u32)dest == 0x80550000;
        if (preview) {
            for (u32 k=0;k<320*240;k++) dest[k]=1;
            profile_cache(id, dest);
        }
        fetch(f.rom, INPUT, size);
        ki_n64_media_lz4((u8 *)INPUT, size, (u8 *)INDICES, 19200);
        const Pixel *palette = (const Pixel *)BOOK;
        const u8 *src = (const u8 *)INDICES;
        for (int y = 0; y < 120; y++) {
            Pixel *row = preview ? dest + (y + 28) * 320 + 18 : dest + y * 160;
            for (int x = 0; x < 160; x += 4, src += 4) {
                if (preview) {
                    for (int k=0;k<4;k++) if (!(row[x+k]&1) || x+k<110) row[x+k]=palette[src[k]];
                    continue;
                }
                row[x] = palette[src[0]];
                row[x + 1] = palette[src[1]];
                row[x + 2] = palette[src[2]];
                row[x + 3] = palette[src[3]];
            }
        }
        return;
    }
#ifdef HYBRID_COLORS
    indexed_frame(f, dest, id >= 11 ? 208 * 160 : 320 * 240);
#else
    fetch(f.rom, INPUT, size);
    if (id >= 11) {
        for (int j = 0; j < 16 * 320; j++) {
            dest[j] = dest[224 * 320 + j] = 1;
        }
        dest += 16 * 320;
    }
    arcade_decode((u8 *)INPUT, f.size >> 24, (const Codebook *)BOOK, dest, id >= 11 ? 208 : 240);
#endif
}

static void begin_clip(u32 id) {
    WORD(WINNER) = id;
    WORD(LAST) = ~0u;
    WORD(TEXTURE) = WORD(MOVIE_DONE) = 0;
}

static void profile_draw(Gfx **list, u32 *context) {
    if (WORD(MOVIE_DONE)) {
        CALL(0x801aec64, u32)(0);
        return;
    }
    draw(list, context);
}

static void profile_init(u32 id, u32 tick) {
    CALL(0x801c321c, u32, u32)(id, tick);
    if (id < 10) {
        begin_clip(id + 22);
    }
}

static void profile_tick(u32 matrix, u32 render, u32 input) {
    if (BYTE(0x802d3648) < 10) {
        matrix = 0x801ae568;
        render = (u32)profile_draw;
    }
    CALL(0x801adb1c, u32, u32, u32)(matrix, render, input);
}
