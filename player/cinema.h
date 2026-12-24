#include "art.h"
/* Story art is decoded once per slide, outside the timing-critical FMV loop.
   Alternate 320x240 buffers so the previous display list remains valid. */
enum {
    STORY = 0x80406094,
    ROUTE = 0x80406098,
    STEP = 0x8040609c,
    BOOT_REEL = 0x804060a0,
    SLIDE_TICK = 0x804060a4,
};

static void change_route(u32 id, u32 hit) {
    if (id < 11 || id >= 21 || !(hit & 0x300))
        return;
    u32 n = variants[id - 11];
    WORD(ROUTE) = (WORD(ROUTE) + (hit & 0x200 ? n - 1 : 1)) % n;
}

// Expand just the caption area in place, backwards to protect unread pixels.
// The 291840-byte result fits either slide buffer. Use the full menu resolution.
static void caption_pixels(Pixel *out, const u8 *bits) {
    Pixel *p = out + 320*168;
    for (int y=143; y>=0; --y)
        for (int x=639; x>=0; --x)
            p[y*640+x]=p[(y/2)*320+x/2];
    for (u32 i=0; i<640*144; i++) {
        if (!(bits[i>>3] & (128>>(i&7)))) continue;
        Pixel *q=p+i;
        q[-641]=q[-640]=q[-639]=q[-1]=q[1]=q[639]=q[640]=q[641]=1;
    }
    for (u32 i=0; i<640*144; i++)
        if (bits[i>>3] & (128>>(i&7))) p[i]=0xffff;
}
static void story_blit(Gfx **list, u32 pixels) {
    blit_rows(list,pixels,0,168,0,320);
    Gfx *p=*list;
    for (u32 y=0; y<144; y+=3) {
        EMIT(0xfd10027f,pixels+320*168*2+y*1280);
        EMIT(0xf5100000 | (160 << 9),0x07000000);
        EMIT(0xe6000000,0);
        EMIT(0xf4000000,0x07000000 | (639 << 14) | (2 << 2));
        EMIT(0xe7000000,0);
        EMIT(0xf5100000 | (160 << 9),0x00080200);
        EMIT(0xf2000000,(639 << 14) | (2 << 2));
        EMIT(0xe4000000 | (640 << 14) | ((339+y)<<2),(336+y)<<2);
        EMIT(0xb3000000,0);
        EMIT(0xb2000000,0x04000400);
        EMIT(0xe7000000,0);
    }
    EMIT(0xf5100000,0x07000000);
    *list=p;
}
enum { ART_READY = 0x804060b0, ART_RUN = 0x804060b4 };
static int slide(Gfx **list, u32 id, int due) {
    const u8 *path = routes[id-11][WORD(ROUTE) % variants[id-11]];
    u32 index = WORD(STORY) ? WORD(STEP)+1 : 0;
    u32 caption = path[index];
    Pixel *out = (Pixel *)(index & 1 ? 0x80440000 : 0x80560000);
    ArtState *run = (ArtState *)ART_RUN;
    if (caption && WORD(ART_READY)!=caption) {
        MovieFrame mask = frames[clips[STORY_MASKS].first + caption - 1];
        MovieFrame img = frames[clips[STORY_IMAGES].first + (mask.size >> 16)];
        fetch(img.rom, INPUT, img.size);
        fetch(ART_FREQ, BOOK, 10240);
        run->pos=0;
        WORD(ART_READY)=caption;
    }
    if (caption && run->pos < 76800) {
        art_decode(out,(const u8 *)INPUT,(const Pixel *)BOOK,(u8 *)0x80500000,run);
        if (run->pos==76800) {
            MovieFrame mask=frames[clips[STORY_MASKS].first+caption-1];
            u32 size = mask.size & 65535;
            fetch(mask.rom, INPUT, size);
            u8 *bits = (u8 *)0x80438000;
            if (ki_n64_media_lz4((u8 *)INPUT, size, bits, 11520)==11520)
                caption_pixels(out,bits);
            CALL(0x80036ca0, void)();
        }
    }
    if (WORD(STORY) ? cycles()-WORD(SLIDE_TICK)>=46875000u*6 : due) {
        if (!caption) WORD(MOVIE_DONE)=1;
        else if (run->pos==76800) {
            WORD(STORY)=(u32)out;
            WORD(STEP)=index;
            WORD(SLIDE_TICK)=cycles();
            WORD(ART_READY)=0;
        }
    }
    if (!WORD(STORY)) return 0;
    story_blit(list,WORD(STORY));
    return 1;
}
