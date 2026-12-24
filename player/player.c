/* Gold USA Rev 2. Only the appended player and its buffers use the Expansion Pak. */
#include "frames.h"

typedef unsigned u32;
typedef unsigned char u8;

typedef struct {
    u32 hi, lo;
} Gfx;

#define WORD(a) (*(volatile u32 *)(a))
#define BYTE(a) (*(volatile u8 *)(a))
#define CALL(a, ...) ((void (*)(__VA_ARGS__))(a))
#define JAL(f) (0x0c000000 | (((u32)(f) >> 2) & 0x03ffffff))

extern int ki_n64_media_lz4(const u8 *, unsigned, u8 *, unsigned);

static void patch(u32 addr, u32 opcode) {
    WORD(addr) = opcode;
    __asm__ volatile("cache 0x15, 0(%0)\n sync\n cache 0x10, 0(%0)" ::"r"(addr) : "memory");
}

static void blit_rows(Gfx **list, u32 pixels, u32 top, u32 bottom, u32 left, u32 right) {
    Gfx *p = *list;
#define EMIT(a, b) (*p++ = (Gfx){a, b})
    EMIT(0xe7000000, 0);
    EMIT(0xba001402, 0);          /* One cycle */
    EMIT(0xba000e02, 0);          /* No TLUT */
    EMIT(0xba001301, 0);          /* No perspective */
    EMIT(0xba000c02, 0);          /* Point sample */
    EMIT(0xb900031d, 0x0f0a4000); /* Opaque */
    EMIT(0xfcffffff, 0xfffcf279); /* TEXEL0 */
    /* 320x6 RGBA16 fits in TMEM. Scale to the 640x480 frontend.
       Gold uses Fast3D's B3/B2 rectangle continuations. */
    for (u32 y = top; y < bottom; y += 6) {
        EMIT(0xfd10013f, pixels + y * 640);
        EMIT(0xf5100000 | (80 << 9), 0x07000000);
        EMIT(0xe6000000, 0);
        EMIT(0xf4000000, 0x07000000 | (319 << 14) | (5 << 2));
        EMIT(0xe7000000, 0);
        EMIT(0xf5100000 | (80 << 9), 0x00080200);
        EMIT(0xf2000000, (319 << 14) | (5 << 2));
        EMIT(0xe4000000 | (right << 15) | ((y + 6) << 3), (left << 15) | (y << 3));
        EMIT(0xb3000000, 0);
        EMIT(0xb2000000, 0x02000200);
        EMIT(0xe7000000, 0);
    }
    /* The gold lettering uses LoadBlock on tile 7 and relies on zero stride. */
    EMIT(0xf5100000, 0x07000000);
    *list = p;
}

enum {
    WINNER = 0x8040600c,
    START = 0x80406000,
    LAST = START + 4,
    TEXTURE = START + 8,
    PIXELS = 320 * 240 * 2
};

#ifdef MOVIE_BANK
#ifdef NATIVE_MOVIES
enum { FIGHTERS = 11 };
#else
enum { FIGHTERS = sizeof(clips) / sizeof(*clips) / 2 };

#endif
#include "movie_player.h"
#else
enum { FIGHTERS = sizeof(clips) / sizeof(*clips) };
#endif

#ifdef ASSET_SWITCH
#include "detail.h"
#endif

#if DEMO || SELECT_DEMO
#include "capture.h"
#endif

static void draw(Gfx **list, u32 *context) {
    u32 id = WORD(WINNER);
    u32 first = clips[id].first, count = clips[id].count;
    u32 duration = frames[first + count - 1].end;
    u32 now = context[1];
#ifdef NATIVE_MOVIES
    if (WORD(LAST) == ~0u) {
        WORD(RENDERED) = WORD(SKIPPED) = WORD(MAX_TIME) = 0;
        WORD(ART_READY)=0;
        prepare(id);
        if (is_profile(id) || (id >= 11 && id < 21)) {
            if (WORD(THEATER) == 2 && WORD(PAGE) != PANEL) {
                for (u32 j = 0; j < PIXELS / 4; j++) {
                    ((u32 *)PANEL)[j] = ((u32 *)WORD(PAGE))[j];
                }
                WORD(PAGE) = PANEL;
            }
            if (is_profile(id)) profile_cache(id, 0);
        }
        WORD(CLOCK_START) = cycles();
        if (id < 22) {
            movie_start(id);
        }
    }
#else
    u32 bytes = PIXELS;
#ifdef MOVIE_BANK
    if (id >= FIGHTERS) {
        bytes = END_PIXELS;
    }
    if (WORD(LAST) == ~0u) {
        movie_start(id);
    }
#endif
#endif
    if (WORD(LAST) == ~0u) {
        WORD(START) = now;
#ifdef MOVIE_BANK
        if (WORD(THEATER) != 2)
#endif
            WORD(0x802d36dc) = 0;
    }
    u32 time = now - WORD(START);
#ifdef NATIVE_MOVIES
    time = (cycles() - WORD(CLOCK_START)) / 781250;
#endif
#ifdef CINEMA
    if (id >= 11 && id < 21 && (WORD(STORY) || (time >= duration && WORD(LAST)==count-1)) && slide(list,id,time>=duration+55)) {
        return;
    }
#endif
#ifdef CINEMA
    // A late update can cover two short holds, especially at the start of
    // Spinal's victory. Borrow the next hold instead of omitting a frame.
    // Keep the original audio clock and Gold's deliberate fast-forward.
    if (WORD(THEATER) || id >= FIGHTERS || BYTE(0x802d36d8) != 3) {
        u32 next = WORD(LAST) + 1;
        if (next + 1 < count && time >= frames[first + next].end)
            time = frames[first + next].end - 1;
    }
#endif
    /* Gold fades out at about tick 282. Delay the text and transition
       together when the movie runs longer than Jago's 270 ticks. */
    u32 delay = duration > 270 ? duration - 270 : 0;
#ifdef MOVIE_BANK
#ifdef NATIVE_MOVIES
        if (is_profile(id)) {
        if (time >= duration + 120) {
            WORD(MOVIE_DONE) = 1;
        }
    } else
#endif
        if (WORD(THEATER) == 2) {
        if (!(id>=11 && id<21) && time >= duration + (id >= FIGHTERS ? 55 : 0)) {
            WORD(MOVIE_DONE) = 1;
        }
    } else if (id >= FIGHTERS) {
        if (id>=21 && time >= duration + 55) {
            WORD(MOVIE_DONE) = 1;
        }
    } else
#endif
        if (BYTE(0x802d36d8) == 3) {
#ifdef MOVIE_BANK
        movie_stop();
#endif
        time *= 3; /* Gold's winner fast-forward */
    } else if (time < delay) {
        /* Zero tells Gold to latch the current tick as the start time. */
        WORD(0x802d36dc) = 0;
    }
#if DEMO
    sample(time, duration);
#endif
    u32 i = WORD(LAST) == ~0u ? 0 : WORD(LAST);
    while (i + 1 < count && frames[first + i].end <= time) {
        ++i;
    }
#ifndef MOVIE_BANK
    if (BYTE(0x802d36d8) == 1 && i > WORD(LAST) + 1) {
        i = WORD(LAST) + 1;
    }
#endif
#ifdef NATIVE_MOVIES
    if (i != WORD(LAST)) {
        u32 start = cycles();
        u32 output =
            WORD(TEXTURE) == 0x80440000 ? (is_profile(id) ? 0x80450000 : 0x80470000) : 0x80440000;
        native_frame(id, i, (Pixel *)output, time);
        CALL(0x80036ca0, void)();
        WORD(TEXTURE) = output;
        WORD(SKIPPED) += i - (WORD(LAST) + 1);
        WORD(RENDERED)++;
        WORD(LAST) = i;
        WORD(COST) = cycles() - start;
        if (WORD(COST) > WORD(MAX_TIME)) {
            WORD(MAX_TIME) = WORD(COST);
        }
    }
#else
    if (i != WORD(LAST)) {
        u8 *input = (u8 *)0x80410000;
        u32 output = WORD(TEXTURE) == 0x80440000 ? 0x80470000 : 0x80440000;
        CALL(0x80000740, u32, u8 *, u32)(frames[first + i].rom, input,
                                         (frames[first + i].size + 15) & ~15);
        if (ki_n64_media_lz4(input, frames[first + i].size, (u8 *)output, bytes) == bytes) {
            CALL(0x80036ca0, void)();
            WORD(TEXTURE) = output;
            WORD(LAST) = i;
#if DEMO
            REPORT->last = i;
            REPORT->decoded++;
#endif
        }
    }
#ifdef MOVIE_BANK
    if (id >= FIGHTERS) {
        if (WORD(TEXTURE)) {
            ending_blit(list, WORD(TEXTURE));
        }
        return;
    }
#endif
#endif
#ifdef NATIVE_MOVIES
    if (is_profile(id)) {
        profile_blit(list, time, duration);
        return;
    }
#endif
    if (WORD(TEXTURE)) {
#ifdef HYBRID_COLORS
        indexed_blit(list, WORD(TEXTURE), id >= 11);
#else
        blit_rows(list, WORD(TEXTURE), 0, 240, 0, 320);
#endif
    }
#ifdef MOVIE_BANK
    if (WORD(THEATER) == 2 || id >= FIGHTERS) {
        return;
    }
#endif
    /* Keep Gold's original timer, announcements, transition and lettering. */
    CALL(0x801c5210, Gfx **, u32 *)(list, context);
#ifdef MOVIE_BANK
    if (WORD(0x80295678) != 6) {
        movie_stop();
    }
#endif
}

static void victory(u32 rank, u32 perfect) {
    CALL(0x801c504c, u32, u32)(rank, perfect);
#ifdef ASSET_SWITCH
    if (WORD(RETAIL)) {
        return;
    }
#endif
    u32 winner = BYTE(0x802d36d9);
    if (winner >= FIGHTERS) {
        return;
    }
    WORD(WINNER) = winner;
#if DEMO
    REPORT->count = REPORT->decoded = 0;
#endif
    WORD(LAST) = ~0u;
    WORD(TEXTURE) = 0;
    patch(0x801ae0a4, 0x3c050000 | (((u32)draw + 0x8000) >> 16));
    patch(0x801ae0b0, 0x24a50000 | ((u32)draw & 65535));
    /* Skip just the static model and backdrop and resume at the text pass. */
    patch(0x801c53ec, 0x3c108029);
    patch(0x801c53f0, 0x08071561);
    patch(0x801c53f4, 0x26105664);
    /* Keep both lines below the face in the final close-up. */
    patch(0x801c55b4, 0x3c01c2e0);
    patch(0x801c5658, 0x3c01c336);
}

#if DEMO
static void sweep(u32 rank, u32 perfect) {
    for (u32 id = 0; id < FIGHTERS; ++id) {
        WORD(0x80295678) = 6;
        BYTE(0x802d36d9) = id;
        BYTE(0x802d36e0) = 0;
        victory(rank, perfect);
        while (WORD(0x80295678) == 6) {
            CALL(0x801ae098, void)();
        }
        export_capture();
    }
}
#endif

#include "selection.h"
#if defined(BODY_ROM) && !DEMO && !SELECT_DEMO
#include "fighter.h"
#endif

static void frontend(void *state) {
#ifdef ASSET_SWITCH
    if (!WORD(BODY_READY)) {
        prepare_switch();
    }
#endif
#ifdef MOVIE_BANK
    load_movies();
    theater_install();
#endif
    /* The victory diagnostic reserves the upper RAM for captures. */
    if (!DEMO) {
        load_selection();
#if defined(BODY_ROM) && !DEMO && !SELECT_DEMO
        load_body();
#endif
    }
    /* The menu overlay is decompressed anew after each fight. */
#if DEMO
    patch(0x801ad72c, JAL(sweep));
    publish(0x4d454e55);
    patch(0x801ad2a8, 0x24020006);
    patch(0x801ad2ac, 0xae220000);
    patch(0x801ad2b4, 0);
    WORD(0x80295684) = 0;
    BYTE(0x80295690) = 1;
    BYTE(0x8004a2f4) = 1;
    BYTE(0x8004a2f5) = 1;
#else
    patch(0x801ad72c, JAL(victory));
#if SELECT_DEMO
    begin_select_demo();
#endif
#endif
    CALL(0x801acb20, void *)(state);
}

__attribute__((section(".entry"))) void install(void) {
#ifdef ASSET_SWITCH
    WORD(RETAIL) = 0;
#endif
#if DEMO || SELECT_DEMO
    publish(0x424f4f54);
#endif
    WORD(READY) = 0;
#ifdef MOVIE_BANK
    WORD(0x80406040) = WORD(MOVIE_VOICE) = 0;
#endif
#ifdef AUDIO_TRIAL
    for (u32 i = 0; i < sizeof(audio_patches) / sizeof(audio_patches[0]); ++i) {
        patch(audio_patches[i].address, audio_patches[i].word);
    }
#endif
#if defined(BODY_ROM) && !DEMO && !SELECT_DEMO
    WORD(BODY_READY) = 0;
#endif
    patch(0x80012378, JAL(frontend));
    CALL(0x8000f960, void)();
}
