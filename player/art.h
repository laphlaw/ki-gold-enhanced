// Each image has its own RGB555 palette and byte-normalized rANS stream.
// The 20 rank distributions are shared across the entire story gallery.
typedef struct { u32 offset,state,l,d,w,pos; } ArtState;
static void art_decode(Pixel *out, const u8 *raw, const Pixel *freq, u8 *scratch, ArtState *run) {
    u8 *lookup = scratch;
    Pixel *base = (Pixel *)(scratch + 0x28000);
    u8 *lists = scratch + 0x30000;
    u8 *idx = scratch + 0x40000;
    if (!run->pos) {
    for (u32 i = 0, pos = 0; i < 5120; ++i) {
        base[i] = pos & 8191;
        u32 end = pos + freq[i];
        while (pos < end) lookup[pos++] = i;
    }
    for (u32 i = 0; i < 256; ++i) {
        u8 *q = lists + i * 256;
        for (u32 j = 0; j < 256; ++j) q[j] = j;
        q[i] = 0;
        q[0] = i;
    }
    run->state = ((u32)raw[512]<<24) | (raw[513]<<16) | (raw[514]<<8) | raw[515];
    run->offset=516;
    run->l=run->d=run->w=0;
    }
    u32 state=run->state;
    const u8 *src=raw+run->offset;
    u32 l=run->l,d=run->d,w=run->w;
    for (u32 i = run->pos; i < run->pos + 6400; ++i) {
        u32 u = i >= 320 ? idx[i-320] : 0;
        u32 t = i >= 640 ? idx[i-640] : 0;
        u32 h = l==u ? (l==d ? 0 : 1) : l==d ? 2 : u==d ? 3 : 4;
        u32 context = 4*h + 2*(w==l) + (t==u);
        u32 low = state & 8191;
        u32 rank = lookup[(context<<13) + low];
        u32 key = (context<<8) + rank;
        state = (state>>13) * freq[key] + low - base[key];
        while (state < (1u<<23)) state = (state<<8) | *src++;
        u8 *q = lists + ((l==d ? u : l)<<8);
        u32 x = q[rank];
        if (rank > 1) {
            do { q[rank] = q[rank-1]; } while (--rank > 1);
            q[1] = x;
        }
        w = l; l = x; d = u;
        idx[i] = x;
        out[i] = ((const Pixel *)raw)[x];
    }
    run->offset=src-raw; run->state=state;
    run->l=l; run->w=w; run->d=d; run->pos+=6400;
}
