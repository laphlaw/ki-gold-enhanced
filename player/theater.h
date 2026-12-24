/* Rev B title callback. Keep the stock game mode and suspend the attract
 * timer while browsing, so the game never treats playback as a win. */
enum {
    THEATER = 0x80406050,
    PICK = THEATER + 4,
    TAB = THEATER + 8,
    HELD = THEATER + 12,
    PAGE = THEATER + 16,
    TRACK = THEATER + 20,
    PANEL = 0x804c0000,
    EXTRA_ROW = 0x804060d0,
    TITLE_TABLE = 0x804060e0,
    GOLD_CURSOR = 0x80127c40,
    TITLE_PRESS = 0x802d33fc,
    GOLD = 0xfcc5,
    INK = 0x0887,
    WHITE = 0xfff9,
    DIM = 0x852b
};

typedef unsigned short Pixel;

static void box(Pixel *p, int x, int y, int w, int h, u32 color) {
    for (int j = 0; j < h; j++) {
        for (int i = 0; i < w; i++) {
            p[(y + j) * 320 + x + i] = color;
        }
    }
}

static void label(Pixel *p, int x, int y, const char *s, int scale, u32 color) {
    static const u8 glyph[][7] = {
        {14, 17, 17, 31, 17, 17, 17}, {30, 17, 17, 30, 17, 17, 30}, {15, 16, 16, 16, 16, 16, 15},
        {30, 17, 17, 17, 17, 17, 30}, {31, 16, 16, 30, 16, 16, 31}, {31, 16, 16, 30, 16, 16, 16},
        {15, 16, 16, 23, 17, 17, 15}, {17, 17, 17, 31, 17, 17, 17}, {31, 4, 4, 4, 4, 4, 31},
        {7, 2, 2, 2, 2, 18, 12},      {17, 18, 20, 24, 20, 18, 17}, {16, 16, 16, 16, 16, 16, 31},
        {17, 27, 21, 21, 17, 17, 17}, {17, 25, 21, 19, 17, 17, 17}, {14, 17, 17, 17, 17, 17, 14},
        {30, 17, 17, 30, 16, 16, 16}, {14, 17, 17, 17, 21, 18, 13}, {30, 17, 17, 30, 20, 18, 17},
        {15, 16, 16, 14, 1, 1, 30},   {31, 4, 4, 4, 4, 4, 4},       {17, 17, 17, 17, 17, 17, 14},
        {17, 17, 17, 17, 17, 10, 4},  {17, 17, 17, 21, 21, 21, 10}, {17, 17, 10, 4, 10, 17, 17},
        {17, 17, 10, 4, 4, 4, 4},     {31, 1, 2, 4, 8, 16, 31}};
    for (; *s; s++, x += 6 * scale) {
        if (*s != ' ') {
            for (int j = 0; j < 7; j++) {
                for (int i = 0; i < 5; i++) {
                    if (glyph[*s - 'A'][j] & (16 >> i)) {
                        box(p, x + i * scale, y + j * scale, scale, scale, color);
                    }
                }
            }
        }
    }
}

#ifdef CINEMA
#define TAB_COUNT 3
static u32 item_count(u32 tab) { return tab == 2 ? 10 : 11; }
static u32 clip_id(void) { return WORD(PICK) + 11 * WORD(TAB); }
#elif defined(NATIVE_MOVIES)
#define TAB_COUNT 3
#else
#define TAB_COUNT 2
#endif
static void theater_page(void) {
    static const char *const names[] = {"JAGO",    "TJ COMBO", "SPINAL", "TUSK",
                                        "GLACIUS", "FULGORE",  "KIM WU", "SABREWULF",
                                        "ORCHID",  "MAYA",     "GARGOS"};
    u32 tab = WORD(TAB), pick = WORD(PICK), id = pick + tab * FIGHTERS;
    Pixel *p = (Pixel *)(WORD(PAGE) == PANEL ? PANEL + 0x30000 : PANEL);
    box(p, 0, 0, 320, 240, INK);
    label(p, 77, 15, "MOVIE THEATER", 2, GOLD);
#ifdef NATIVE_MOVIES
    for (u32 i = 0; i < 3; i++) {
        box(p, 20 + 93 * i, 38, 92, 17, i == tab ? GOLD : 0x214f);
        label(p, 39 + i * 93, 43,
              i == 0   ? "VICTORIES"
              : i == 1 ? "ENDINGS"
                       : "ATTRACT",
              1, i == tab ? INK : WHITE);
    }
#else
    for (u32 i = 0; i < 2; i++) {
        box(p, 20 + 140 * i, 38, 139, 17, i == tab ? GOLD : 0x214f);
        label(p, 62 + i * 140, 43, i ? "ENDINGS" : "VICTORIES", 1, i == tab ? INK : WHITE);
    }
#endif
#ifdef CINEMA
    for (u32 i = 0; i < item_count(tab); i++) {
        const char *name = names[i];
#else
    for (u32 i = 0; i < FIGHTERS - (tab == 2); i++) {
        const char *name = names[i];
#endif
        int y = 61 + 13 * i;
        box(p, 20, y, 96, 12, i == pick ? 0x9a45 : 0x110b);
        if (i == pick) {
            box(p, 20, y, 3, 12, GOLD);
        }
        label(p, 31, y + 2, name, 1, i == pick ? WHITE : DIM);
    }
    // A still from the selected clip, decoded only when the selection changes.
#ifdef NATIVE_MOVIES
    u32 w = 320, h = 240;
#ifdef HYBRID_COLORS
    if (tab == 1) {
        w = 208;
        h = 160;
    }
#endif
    Pixel *dst = (Pixel *)0x80550000;
    prepare(id);
    native_frame(id, clips[id].count / 3, dst, 0);
    box(p, 127, 61, 172, 130, GOLD);
    {
#else
    u32 w = tab ? 208 : 320, h = tab ? 160 : 240;
    MovieFrame f = frames[clips[id].first + clips[id].count / 3];
    u8 *src = (u8 *)0x80410000;
    Pixel *dst = (Pixel *)0x80550000;
    CALL(0x80000740, u32, u8 *, u32)(f.rom, src, (f.size + 15) & ~15);
    box(p, 127, 61, 172, 130, GOLD);
    if (ki_n64_media_lz4(src, f.size, (u8 *)dst, w * h * 2) == w * h * 2) {
#endif
        for (int y = 0; y < 128; y++) {
            for (int x = 0; x < 170; x++) {
                p[(62 + y) * 320 + 128 + x] = dst[(y * h / 128) * w + x * w / 170];
            }
        }
    }
#ifdef CINEMA
    if (tab == 1 && pick < 10) {
        label(p, 126, 196, "L R  STORY", 1, DIM);
        for (u32 i = 0; i < variants[pick]; i++)
            box(p, 195 + 12 * i, 196, 9, 6, i == WORD(ROUTE) ? GOLD : 0x4211);
    } else
#endif
        label(p, 129, 196,
              tab == 2 ? "ARCADE PROFILE"
              : tab    ? "ARCADE ENDING"
                       : "ARCADE VICTORY",
              1, DIM);
    box(p, 20, 209, 279, 1, GOLD);
    label(p, 24, 214, "UP DOWN  SELECT     LEFT RIGHT  TYPE", 1, WHITE);
    label(p, 24, 224, "A  PLAY    B  BACK    START  SKIP", 1, GOLD);
    CALL(0x80036ca0, void)();
    WORD(PAGE) = (u32)p;
}

static int theater_title(void) { return WORD(0x80295678) == 0 && (WORD(0x802a20e8) & 0x10); }

static void theater_back(void) {
    movie_stop();
    WORD(THEATER) = 1;
    WORD(MOVIE_DONE) = 0;
}

static void theater_draw(Gfx **list, u32 *context) {
    if (!WORD(THEATER)) {
        // Expose row eight only to the title renderer, never to game-mode logic.
        u32 cursor = BYTE(GOLD_CURSOR);
        if (WORD(EXTRA_ROW) && cursor == 7 && theater_title())
            BYTE(GOLD_CURSOR) = 8;
        CALL(0x801ade04, Gfx **, u32 *)(list, context);
        BYTE(GOLD_CURSOR) = cursor;
        return;
    }
    WORD(0x802d3420) = context[1];
    if (WORD(THEATER) == 2) {
        if (!WORD(MOVIE_DONE)) {
            draw(list, context);
            return;
        }
        theater_back();
    }
    blit_rows(list, WORD(PAGE), 0, 240, 0, 320);
}

static void theater_input(u32 side, u32 pad, u32 down, u32 press, u32 *ctx) {
    u32 hit = press & ~WORD(HELD);
    if (!side) {
        WORD(HELD) = press;
    }
    if (!WORD(THEATER)) {
        u32 stage = BYTE(0x8029568a);
        int title = theater_title() && (stage == 1 || stage == 5);
        u32 previous = WORD(TITLE_PRESS + side * 8);
        u32 cursor = BYTE(GOLD_CURSOR);
        if (title && cursor == 7 && WORD(EXTRA_ROW) && (press & ~previous & 0x1000)) {
            WORD(TITLE_PRESS + side * 8) = press;
            WORD(TRACK) = BYTE(0x801ce500);
            CALL(0x8002a9d0, void)();
            WORD(THEATER) = 1;
            theater_page();
        } else {
            if (title && cursor == 7 && WORD(EXTRA_ROW))
                BYTE(GOLD_CURSOR) = 8;
            if (title && (press & 0x1000))
                press &= ~0xc00u; // Start confirms the current selection.
            CALL(0x801be3cc, u32, u32, u32, u32, u32 *)(side, pad, down, press, ctx);
            WORD(EXTRA_ROW) = title && BYTE(GOLD_CURSOR) == 8;
            if (WORD(EXTRA_ROW))
                BYTE(GOLD_CURSOR) = 7;
        }
        return;
    }
    if (side) {
        return;
    }
#ifdef CINEMA
    if (WORD(THEATER) == 1 && WORD(TAB) == 1 && WORD(PICK) < 10 && (hit & 48)) {
        change_route(clip_id(), hit & 32 ? 0x200 : 0x100);
        theater_page();
        return;
    }
#endif
    if (WORD(THEATER) == 2) {
        if (hit & 0x5000) {
            theater_back();
        }
    } else if (hit & 0x4000) {
        WORD(THEATER) = 0;
        BYTE(0x801ce500) = 255;
        CALL(0x801aead4, u32)(WORD(TRACK));
    } else if (hit & 0x9000) {
#ifdef CINEMA
        WORD(STORY) = 0;
        WORD(WINNER) = clip_id();
#else
        WORD(WINNER) = WORD(PICK) + WORD(TAB) * FIGHTERS;
#endif
        WORD(LAST) = ~0u;
        WORD(TEXTURE) = WORD(MOVIE_DONE) = 0;
        WORD(THEATER) = 2;
    } else if (hit & 0xf00) {
#ifdef CINEMA
        WORD(ROUTE) = 0;
        if (hit & 0x300) {
            WORD(TAB) = (WORD(TAB) + ((hit & 0x200) ? TAB_COUNT - 1 : 1)) % TAB_COUNT;
            if (WORD(PICK) >= item_count(WORD(TAB)))
                WORD(PICK) = 0;
        } else {
            u32 n = item_count(WORD(TAB));
            WORD(PICK) = (WORD(PICK) + ((hit & 0x800) ? n - 1 : 1)) % n;
        }
#else
        if (hit & 0x300) {
            WORD(TAB) = (WORD(TAB) + ((hit & 0x200) ? TAB_COUNT - 1 : 1)) % TAB_COUNT;
            if (WORD(TAB) == 2 && WORD(PICK) == 10) {
                WORD(PICK) = 0;
            }
        } else {
            u32 n = FIGHTERS - (WORD(TAB) == 2);
            WORD(PICK) = (WORD(PICK) + ((hit & 0x800) ? n - 1 : 1)) % n;
        }
#endif
        theater_page();
    }
}

static void theater_tick(u32 matrix, u32 render, u32 input) {
    (void)render;
    (void)input;
    CALL(0x801adb1c, u32, u32, u32)(matrix, (u32)theater_draw, (u32)theater_input);
}

static void theater_install(void) {
#ifdef CINEMA
    WORD(ROUTE) = WORD(STORY) = 0;
#endif
    WORD(THEATER) = WORD(HELD) = WORD(PICK) = WORD(TAB) = WORD(PAGE) = 0;
    WORD(EXTRA_ROW) = 0;
    for (u32 i = 0; i < 8; i++)
        WORD(TITLE_TABLE + i * 4) = WORD(0x801d2f88 + i * 4);
    WORD(TITLE_TABLE + 32) = (u32)"MOVIE THEATER";
    // Iterate -1..7 with table base shifted one slot. Gold also uses the
    // loop limit (8) to identify the centered row, so keep it unchanged.
    patch(0x801b2374, 0x2411ffff);
    patch(0x801b25b4, 0x3c068040);
    patch(0x801b25c4, 0x8cc660e4);
    // The cursor clamps at both ends. Scroll linearly past position 127.
    patch(0x801b2660, 0x24010001);
    patch(0x801b268c, 0x24010000);
    patch(0x801b26f8, 0x01807025);
    patch(0x801b2728, 0x0300c825);
    patch(0x801be4c8, 0x240d0008);
    patch(0x801be4d4, 0x29810009);
    CALL(0x80036ca0, void)();
    patch(0x801adea8, JAL(theater_tick));
}
