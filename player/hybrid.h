/* A palette and a single independently seekable LZ4 index plane per frame.
 * Keep the palette in the same double buffer until Fast3D has consumed it. */
enum { PAL_OFFSET = 0x13000 };
#ifndef VICTORY_COLORS
#define VICTORY_COLORS HYBRID_COLORS
#endif
_Static_assert(VICTORY_COLORS <= 256 && VICTORY_COLORS % 4 == 0, "Invalid victory TLUT");

static void indexed_frame(MovieFrame f, Pixel *dest, u32 bytes) {
    u32 palette_bytes = 2 * (bytes == 320 * 240 ? VICTORY_COLORS : HYBRID_COLORS);
    fetch(f.rom, INPUT, f.size);
    int preview = (u32)dest == 0x80550000;
    u8 *indices = preview ? (u8 *)0x80440000 : (u8 *)dest;
    ki_n64_media_lz4((u8 *)(INPUT + palette_bytes), f.size - palette_bytes, indices, bytes);
    if (preview) {
        const Pixel *colors = (const Pixel *)INPUT;
        for (u32 j = 0; j < bytes; j++)
            dest[j] = colors[indices[j]];
    } else {
        for (u32 j = 0; j < palette_bytes; j += 4)
            WORD((u32)dest + PAL_OFFSET + j) = WORD(INPUT + j);
    }
}

static void indexed_blit(Gfx **list, u32 pixels, int ending) {
    u32 w = ending ? 208 : 320, h = ending ? 160 : 240, rows = ending ? 8 : 6;
    u32 line = (w / 8) << 9, dy = ending ? 12 : 8;
    Gfx *p = *list;
    EMIT(0xe7000000, 0);
    EMIT(0xba001402, 0);
    EMIT(0xba000e02, 0x8000);
    EMIT(0xba001301, 0);
    EMIT(0xba000c02, 0);
    EMIT(0xb900031d, 0x0f0a4000);
    EMIT(0xfcffffff, 0xfffcf279);
    EMIT(0xfd100000, pixels + PAL_OFFSET);
    EMIT(0xe8000000, 0);
    EMIT(0xf5000100, 0x07000000);
    EMIT(0xe6000000, 0);
    EMIT(0xf0000000, 0x07000000 | (((ending ? HYBRID_COLORS : VICTORY_COLORS) - 1) << 14));
    EMIT(0xe7000000, 0);
    u32 size = ((w - 1) << 14) | ((rows - 1) << 2);
    for (u32 y = 0; y < h; y += rows) {
        EMIT(0xfd480000 | (w - 1), pixels + y * w);
        EMIT(0xf5480000 | line, 0x07000000);
        EMIT(0xe6000000, 0);
        EMIT(0xf4000000, 0x07000000 | size);
        EMIT(0xe7000000, 0);
        EMIT(0xf5480000 | line, 0x00080200);
        EMIT(0xf2000000, size);
        EMIT(0xe4000000 | (640 << 14) | ((y + rows) * dy), y * dy);
        EMIT(0xb3000000, 0);
        EMIT(0xb2000000, ending ? (333 << 16) | 341 : 0x02000200);
        EMIT(0xe7000000, 0);
    }
    EMIT(0xba000e02, 0);
    EMIT(0xf5100000, 0x07000000);
    *list = p;
}
