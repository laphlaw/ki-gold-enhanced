/* Gold's sound player accepts an explicit bank per call. Keep movie voices
 * separate from the effects and instruments it uses for gameplay. */
enum {
    MOVIE_DONE = 0x80406010,
    MOVIE_VOICE = 0x80406014,
    MOVIE_CTL = 0x804b0000,
    END_PIXELS = 208 * 160 * 2
};

_Static_assert(MOVIE_INDEX_SIZE <= 65536 && MOVIE_BANK_SIZE <= 65536, "Movie tables too large");

static void movie_stop(void) {
    if (WORD(MOVIE_VOICE)) {
        CALL(0x8002f798, u32)(WORD(MOVIE_VOICE));
        WORD(MOVIE_VOICE) = 0;
    }
}

static void movie_start(u32 id) {
    movie_stop();
    CALL(0x8002f594, u32, u32, u32)(WORD(MOVIE_CTL + 4), id + 1, MOVIE_VOICE);
}

#ifndef NATIVE_MOVIES
static void ending_blit(Gfx **list, u32 pixels) {
    Gfx *p = *list;
    EMIT(0xe7000000, 0);
    EMIT(0xba001402, 0);
    EMIT(0xba000e02, 0);
    EMIT(0xba001301, 0);
    EMIT(0xba000c02, 0);
    EMIT(0xb900031d, 0x0f0a4000);
    EMIT(0xfcffffff, 0xfffcf279);
    for (u32 y = 0; y < 160; y += 8) {
        EMIT(0xfd1000cf, pixels + y * 416);
        EMIT(0xf5100000 | (52 << 9), 0x07000000);
        EMIT(0xe6000000, 0);
        EMIT(0xf4000000, 0x07000000 | (207 << 14) | (7 << 2));
        EMIT(0xe7000000, 0);
        EMIT(0xf5100000 | (52 << 9), 0x00080200);
        EMIT(0xf2000000, (207 << 14) | (7 << 2));
        EMIT(0xe4000000 | (640 << 14) | ((y + 8) * 12), y * 12);
        EMIT(0xb3000000, 0);
        EMIT(0xb2000000, (333 << 16) | 341);
        EMIT(0xe7000000, 0);
    }
    EMIT(0xf5100000, 0x07000000);
    *list = p;
}

#endif
static void draw(Gfx **, u32 *);

#ifdef NATIVE_MOVIES
#include "native_player.h"
#endif
static void ending_input(u32 side, u32 pad, u32 down, u32 press) {
    (void)pad;
    (void)down;
    if (side + 1 == BYTE(0x80295690) && (press & 0x1000)) {
        WORD(MOVIE_DONE) = 1;
    }
}

#ifdef CINEMA
// Sample the clear time once. Mix both clocks so frame-aligned clears
// vary without advancing Gold's gameplay RNG. Route counts are 1, 4 or 8.
static u32 ending_route(u32 id, u32 clock, u32 tick) {
    u32 x = clock ^ (tick * 0x9e3779b9u) ^ (id * 0x85ebca6bu);
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x % variants[id];
}
#endif

// Replace the solo story initializer, retaining Gold's victory audio cleanup.
// The team ending uses a different call site and stays on its native path.
static void ending(u32 id, u32 costume) {
    if (id >= FIGHTERS) {
        CALL(0x801c5e08, u32, u32)(id, costume);
        return;
    }
    BYTE(0x802d3705) = id;
    WORD(0x80295668) = WORD(0x8029566c) = WORD(0x80295670) = 0;
    CALL(0x800368c0, u32)(1);
    CALL(0x8002f89c, void)();
    CALL(0x801aead4, u32)(40);
    BYTE(0x801ce504) = 0;
    WORD(WINNER) = id + FIGHTERS;
    WORD(LAST) = ~0u;
    WORD(TEXTURE) = WORD(MOVIE_DONE) = 0;
#ifdef CINEMA
    WORD(STORY) = 0;
    WORD(ROUTE) = ending_route(id, cycles(), WORD(0x802c9cf4));
    const u32 limit = 2600;
#else
    const u32 limit = 720;
#endif
    u32 start = WORD(0x802c9cf4);
    while (!WORD(MOVIE_DONE) && WORD(0x80295678) == 8 && WORD(0x802c9cf4) - start < limit) {
        CALL(0x801adb1c, u32, u32, u32)(0x801ae568, (u32)draw, (u32)ending_input);
    }
    movie_stop();
    CALL(0x801aebb0, void)();
    // Use the queued next scene (credits on a normal clear), including on Start.
    if (WORD(0x80295678) == 8)
        CALL(0x801aec64, u32)(WORD(0x8029567c));
}

static void load_movies(void) {
    if (!WORD(0x80406040)) {
        CALL(0x80000740, u32, u32, u32)(MOVIE_INDEX, (u32)frames, MOVIE_INDEX_SIZE);
        CALL(0x80000740, u32, u32, u32)(MOVIE_BANK, MOVIE_CTL, MOVIE_BANK_SIZE);
        CALL(0x80037754, u32, u32)(MOVIE_CTL, 0x9b9ac0);
        WORD(0x80406040) = 1;
    }
#ifdef NATIVE_MOVIES
    fetch(PORTRAIT_INDEX, 0x804ad000, 30 * 8);
    patch(0x801ad6b4, JAL(profile_init));
    patch(0x801adf6c, JAL(profile_tick));
#endif
    patch(0x801ad7c4, JAL(ending));
}

#include "theater.h"
