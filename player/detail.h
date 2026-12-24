/* Rev 2 pause screen. Gold owns both sets of controls and both players.
 * Keep both sound banks live so voices can finish after a switch. */
enum {
    RETAIL = 0x80406090,
    HELD = RETAIL + 4,
    TRIAL_BANK = HELD + 4,
    SPARE = TRIAL_BANK + 4,
    RETAIL_MUSIC = SPARE + 4,
    RETAIL_SFX = RETAIL_MUSIC + 4,
    RETAIL_FRAMES = RETAIL_SFX + 4,
    C_UP = 0x0008,
    Z_BUTTON = 0x2000,
    L_BUTTON = 0x20,
    R_BUTTON = 0x10,
    LABELS = 0x8040b000,
    WIDTH = 120,
    HEIGHT = 10,
    BYTES = WIDTH * HEIGHT * 2,
    SECOND_SEQUENCE = 0x804f2000,
    RETAIL_FX = 0x804f6000,
    FX_SIZE = 0xa620,
    BANK = 0x80066b30,
    SEQUENCES = 0x80066b18,
    LENGTHS = 0x800668c0,
    MUSIC = 0x800668b0,
    BUFFER = 0x80066920,
    TRACK = 0x80048028
};

_Static_assert(LABELS + 8 * BYTES <= 0x80410000, "Labels overlap idle cache");
_Static_assert(SECOND_SEQUENCE + 15000 <= RETAIL_FX, "Music overlaps retail sound bank");
#define HALF(a) (*(volatile unsigned short *)(a))

static void set_effects(u32 retail) {
    WORD(RETAIL_SFX) = retail;
    WORD(BANK) = retail ? WORD(RETAIL_FX + 4) : WORD(TRIAL_BANK);
}

static void set_music(u32 retail) {
    WORD(RETAIL_MUSIC) = retail;
    for (u32 i = 0; i < sizeof(songs) / sizeof(*songs); ++i) {
        u32 slot = songs[i][0];
        u32 entry = WORD(SEQUENCES) + 4 + 8 * slot;
        u32 length = songs[i][2 + retail * 2];
        WORD(entry) = songs[i][1 + retail * 2];
        WORD(entry + 4) = length;
        HALF(LENGTHS + slot * 2) = length;
        if (HALF(TRACK) == slot) {
            /* Gold caches a song by number. Force a reload and let its
             * sequencer stop the old song before reusing the old buffer. */
            HALF(TRACK) = 0xffff;
            if (WORD(WORD(MUSIC) + 44)) {
                u32 old = WORD(BUFFER);
                WORD(BUFFER) = WORD(SPARE);
                WORD(SPARE) = old;
                CALL(0x8002a790, u32)(slot);
                CALL(0x8002a718, void)();
                CALL(0x8002a928, u32)(18000);
            }
        }
    }
}

static void pause_detail(Gfx **list) {
    CALL(0x80026798, Gfx **)(list);
    if (BYTE(0x8004a302) >= 3) {
        WORD(HELD) = ~0u;
        return; /* Leave the quit confirmation alone. */
    }
    u32 owner = BYTE(0x8004a304) & 1;
    u32 down = HALF(0x800683a8 + 6 * owner);
    u32 pressed = down & ~WORD(HELD);
    WORD(HELD) = down;
    if (pressed & Z_BUTTON) {
        WORD(RETAIL) ^= 1;
    }
    if ((pressed & C_UP) && !WORD(RETAIL)) {
        WORD(RETAIL_FRAMES) ^= 1;
    }
    if (pressed & L_BUTTON) {
        set_music(WORD(RETAIL_MUSIC) ^ 1);
    }
    if (pressed & R_BUTTON) {
        set_effects(WORD(RETAIL_SFX) ^ 1);
    }
    Gfx *p = *list;

    enum {
        X = (320 - WIDTH) / 2,
        Y = 135,
        STRIDE8 = WIDTH / 4,
        SIZE = ((WIDTH - 1) << 14) | ((HEIGHT - 1) << 2)
    };

    EMIT(0xe7000000, 0);
    EMIT(0xba001402, 0);
    EMIT(0xba000e02, 0);
    EMIT(0xba001301, 0);
    EMIT(0xba000c02, 0);
    EMIT(0xb900031d, 0x0f0a4000);
    EMIT(0xfcffffff, 0xfffcf279);
    const u32 modes[] = {WORD(RETAIL), WORD(RETAIL) | WORD(RETAIL_FRAMES), WORD(RETAIL_MUSIC),
                         WORD(RETAIL_SFX)};
    for (u32 i = 0; i < 4; ++i) {
        u32 y = Y + i * HEIGHT;
        EMIT(0xfd100000 | (WIDTH - 1), LABELS + (2 * i + modes[i]) * BYTES);
        EMIT(0xf5100000 | (STRIDE8 << 9), 0x07000000);
        EMIT(0xe6000000, 0);
        EMIT(0xf4000000, 0x07000000 | SIZE);
        EMIT(0xe7000000, 0);
        EMIT(0xf5100000 | (STRIDE8 << 9), 0x00080200);
        EMIT(0xf2000000, SIZE);
        EMIT(0xe4000000 | ((X + WIDTH) << 14) | ((y + HEIGHT) << 2), (X << 14) | (y << 2));
        EMIT(0xb3000000, 0);
        EMIT(0xb2000000, 0x04000400);
        EMIT(0xe7000000, 0);
    }
    *list = p;
}

static void pause_volume(u32 volume) {
    WORD(HELD) = ~0u; /* Require a fresh press after Start. */
    CALL(0x8002a928, u32)(volume);
}

static void prepare_switch(void) {
    static const u8 glyphs[][7] = {
        ['C' - 'A'] = {14, 17, 16, 16, 16, 17, 14}, ['F' - 'A'] = {31, 16, 16, 30, 16, 16, 16},
        ['G' - 'A'] = {14, 17, 16, 23, 17, 17, 14}, ['H' - 'A'] = {17, 17, 17, 31, 17, 17, 17},
        ['U' - 'A'] = {17, 17, 17, 17, 17, 17, 14}, ['A' - 'A'] = {14, 17, 17, 31, 17, 17, 17},
        ['D' - 'A'] = {30, 17, 17, 17, 17, 17, 30}, ['E' - 'A'] = {31, 16, 16, 30, 16, 16, 31},
        ['I' - 'A'] = {14, 4, 4, 4, 4, 4, 14},      ['L' - 'A'] = {16, 16, 16, 16, 16, 16, 31},
        ['M' - 'A'] = {17, 27, 21, 21, 17, 17, 17}, ['N' - 'A'] = {17, 25, 25, 21, 19, 19, 17},
        ['P' - 'A'] = {30, 17, 17, 30, 16, 16, 16}, ['R' - 'A'] = {30, 17, 17, 30, 20, 18, 17},
        ['S' - 'A'] = {15, 16, 16, 14, 1, 1, 30},   ['T' - 'A'] = {31, 4, 4, 4, 4, 4, 4},
        ['X' - 'A'] = {17, 17, 10, 4, 10, 17, 17},  ['Z' - 'A'] = {31, 1, 2, 4, 8, 16, 31}};
    static const char labels[][20] = {
        "Z FIGHTERS   ARCADE", "Z FIGHTERS   RETAIL", "C FRAMES     ARCADE", "C FRAMES     RETAIL",
        "L MUSIC      ARCADE", "L MUSIC      RETAIL", "R SFX        ARCADE", "R SFX        RETAIL",
    };
    for (u32 mode = 0; mode < 8; ++mode) {
        const char *text = labels[mode];
        u32 base = LABELS + mode * BYTES;
        for (u32 y = 0; y < HEIGHT; y++) {
            for (u32 x = 0; x < WIDTH; x++) {
                u32 color = x < (mode == 2 || mode == 3 ? 15 : 12) ? 0xfe09
                            : (y == 0 || y == HEIGHT - 1)          ? 0x9283
                                                                   : 0x0845;
                u32 pos = (x - 4) / 6, col = (x - 4) % 6;
                if (pos < 19 && col < 5 && y >= 1 && y < 8 && text[pos] != ' ' &&
                    (glyphs[text[pos] - 'A'][y - 1] & (16 >> col))) {
                    color = !pos ? 1 : pos < 13 ? 0xffff : (mode & 1) ? 0xfe93 : 0x57ff;
                }
                if ((mode == 2 || mode == 3) && x >= 9 && x <= 13 &&
                    (y == 4 || (y == 3 && x >= 10 && x <= 12) || (y == 2 && x == 11))) {
                    color = 1;
                }
                HALF(base + 2 * (y * WIDTH + x)) = color;
            }
        }
    }
    CALL(0x80036ca0, void)();
    CALL(0x80000740, u32, u32, u32)(0x9af4a0, RETAIL_FX, FX_SIZE);
    CALL(0x80037754, u32, u32)(RETAIL_FX, 0x9b9ac0);
    WORD(TRIAL_BANK) = WORD(BANK);
    WORD(SPARE) = SECOND_SEQUENCE;
    WORD(RETAIL_FRAMES) = 0;
    set_effects(1);
    set_music(1);
    patch(0x80011f20, JAL(pause_volume));
    patch(0x800112cc, JAL(pause_detail));
}
