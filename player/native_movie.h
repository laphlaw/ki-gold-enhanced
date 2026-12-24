/* KI2 bitstreams, byte-for-byte from the disk. The builder indexes frame
 * boundaries and emits a short-code table with binary tails per clip. */
typedef unsigned short Pixel;
typedef signed short Coeff;

typedef struct {
    u32 prefix[6][256];
    Coeff quant[2][64];
    u8 order[64];
    u32 tail[];
} Codebook;

typedef struct {
    const u8 *src;
    u32 bit;
    const Codebook *book;
} Reader;

static inline __attribute__((always_inline)) int symbol(Reader *s, u32 tree) {
    u32 b = s->bit;
    const u8 *p = s->src + (b >> 3);
    u32 word = (p[0] | (p[1] << 8)) >> (b & 7);
    u32 v = s->book->prefix[tree][word & 255];
    if ((int)v >= 0) {
        s->bit = b + (v >> 16);
    } else {
        b += 8;
        do {
            v = s->book->tail[(v & 0x7fffffff) + ((s->src[b >> 3] >> (b & 7)) & 1)];
            b++;
        } while ((int)v < 0);
        s->bit = b;
    }
    return (Coeff)v;
}

/* Same symmetric integer transform as runtime/movie.c. Transpose on store. */
static inline __attribute__((always_inline)) void transform_line(const Coeff *in, Coeff *out) {
    int a = 23 * in[0], b = 24 * in[4], c = 29 * in[2] + 14 * in[6], d = 12 * in[2] - 28 * in[6];
    int e0 = a + b + c, e1 = a - b + d, e2 = a - b - d, e3 = a + b - c;
    int o0 = 32 * in[1] + 26 * in[3] + 16 * in[5] + 4 * in[7];
    int o1 = 26 * in[1] - 6 * in[3] - 32 * in[5] - 16 * in[7];
    int o2 = 16 * in[1] - 32 * in[3] + 4 * in[5] + 28 * in[7];
    int o3 = 6 * in[1] - 16 * in[3] + 28 * in[5] - 32 * in[7];
    out[0] = (e0 + o0) >> 6;
    out[56] = (e0 - o0) >> 6;
    out[8] = (e1 + o1) >> 6;
    out[48] = (e1 - o1) >> 6;
    out[16] = (e2 + o2) >> 6;
    out[40] = (e2 - o2) >> 6;
    out[24] = (e3 + o3) >> 6;
    out[32] = (e3 - o3) >> 6;
}

static inline void constant_line(Coeff *out, int v) {
    out[0] = out[8] = out[16] = out[24] = out[32] = out[40] = out[48] = out[56] = v;
}

static void unpack_block(Reader *s, u32 component, Coeff *out) {
    Coeff c[64] __attribute__((aligned(8))), tmp[64];
    const Coeff *q = s->book->quant[!!component];
    int dc = (Coeff)(symbol(s, component * 2) * q[0] + (component ? 0 : 991));
    int v = symbol(s, component * 2 + 1);
    if (!v) {
        int value = (((dc * 23) >> 6) * 23) >> 6;
        unsigned long long val = (unsigned short)value;
        val |= val << 16;
        val |= val << 32;
        for (int i = 0; i < 16; i++) {
            ((unsigned long long *)out)[i] = val;
        }
        return;
    }
    for (int i = 0; i < 16; i++) {
        ((unsigned long long *)c)[i] = 0;
    }
    c[0] = dc;
    u32 idx = 0, mask = 0;
    do {
        idx += v & 63;
        if (idx >= 64) {
            break;
        }
        u32 pos = s->book->order[idx], col = pos & 7;
        if (pos >= 8) {
            mask |= 1u << col;
        }
        c[col * 8 + (pos >> 3)] = q[idx] * (v >> 6);
    } while ((v = symbol(s, component * 2 + 1)));
    for (int x = 0; x < 8; x++) {
        if (mask & (1u << x)) {
            transform_line(c + x * 8, tmp + x);
        } else {
            constant_line(tmp + x, (c[x * 8] * 23) >> 6);
        }
    }
    for (int y = 0; y < 8; y++) {
        transform_line(tmp + y * 8, out + y);
    }
}

static inline u32 channel(int v) {
    return (u32)v < 256 ? (u32)v >> 3 : v < 0 ? 0 : 31;
}

/* All decoded channel sums in the v1.4 streams fall in [-166,357].
 * Keep extra guard space at both ends of the clamp tables. */
#ifdef HOST_CHECK
static Pixel lookup[3 * 768];
#define CLAMP (lookup + 256)
#else
#define CLAMP ((Pixel *)0x80438200)
#endif
static void fill_colors(void) {
    for (int j = -256; j < 512; j++) {
        u32 x = channel(j);
        CLAMP[j] = x << 11;
        CLAMP[768 + j] = x << 6;
        CLAMP[1536 + j] = (x << 1) | 1;
    }
}

static int arcade_decode(const u8 *src, u32 bit, const Codebook *book, Pixel *p, u32 h) {
    Reader s = {src, bit + 56, book};
    for (u32 y = 0; y < h; y += 16) {
        for (u32 x = 0; x < 320; x += 16) {
            Pixel *base = p + 320 * y + x;
            u32 present = (src[s.bit >> 3] >> (s.bit & 7)) & 1;
            s.bit++;
            if (!present) {
                for (int j = 0; j < 16; j++) {
                    for (int i = 0; i < 16; i++) {
                        base[j * 320 + i] = 1;
                    }
                }
                continue;
            }
            Coeff blocks[6][64] __attribute__((aligned(8)));
            for (int i = 0; i < 6; i++) {
                unpack_block(&s, i < 4 ? 0 : i - 3, blocks[i]);
            }
            for (int n = 0; n < 4; n++) {
                Pixel *dst = base + (n & 1) * 8 + (n >> 1) * 2560;
                int start = (n >> 1) * 4 + (n & 1) * 32;
                for (int k = 0; k < 8; k += 2) {
                    for (int j = 0; j < 8; j += 2) {
                        int ix = start + (k >> 1) * 8 + (j >> 1);
                        int u = blocks[4][ix], v = blocks[5][ix];
                        Coeff *l = blocks[n] + 8 * k + j;
                        Pixel *q = dst + 320 * j + k;
                        const Pixel *red = CLAMP + 2 * v, *green = CLAMP + 768 - u - v,
                                    *blue = CLAMP + 1536 + 4 * u;
#define PIX(lum) (red[lum] | green[lum] | blue[lum])
                        q[0] = PIX(l[0]);
                        q[1] = PIX(l[8]);
                        q[320] = PIX(l[1]);
                        q[321] = PIX(l[9]);
#undef PIX
                    }
                }
            }
        }
    }
    return s.bit;
}
