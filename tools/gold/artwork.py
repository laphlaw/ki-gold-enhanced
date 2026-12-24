"""Encode 64 story backgrounds with shared context tables and per-image palettes."""

import ctypes, struct
import numpy as np


def configure(path):
    global codec, ranker
    codec = ctypes.CDLL(str(path))
    ranker = codec.ranker


def ranks(a):
    a = np.ascontiguousarray(a)
    r = np.empty_like(a)
    ctx = np.empty_like(a)
    ranker(
        *[
            ctypes.c_void_p(t.ctypes.data) if hasattr(t, "ctypes") else t
            for t in (a, 256, r, ctx)
        ]
    )
    return r, ctx


def quant(p):
    from palette_order import nearest

    hist = np.bincount(p.ravel(), minlength=65536)
    v = np.nonzero(hist)[0]
    rgb = ((v[:, None] >> [11, 6, 1]) & 31).astype("i")
    w = hist[v]
    c = np.zeros((256, 3))
    dist = np.ones(len(v)) * 9999
    for i in range(256):
        c[i] = rgb[np.argmax(dist * w**0.64)]
        dist = np.minimum(dist, ((rgb - c[i]) ** 2).sum(1))
    for i in range(7):
        ix = nearest(c, rgb)
        c = np.stack(
            [np.bincount(ix, w * y, minlength=256) for y in rgb.T], 1
        ) / np.maximum(1, np.bincount(ix, w, minlength=256)[:, None])
    c = np.rint(c).astype("i")
    ids = np.zeros(65536, "u1")
    ids[v] = nearest(c, rgb)
    return ids[p], c


def rgb(p):
    return ((p[..., None] >> [11, 6, 1]) & 31).astype("i")


def option(p, a, c, tol):
    orig = rgb(p)
    err = ((orig - c[a]) ** 2).sum(2)
    a = a.copy()
    c = c.astype("i")
    codec.choose(*[ctypes.c_void_p(x.ctypes.data) for x in (a, orig, c)], tol)
    n = a.ravel()
    cnt = np.maximum(1, np.bincount(n, minlength=256))
    co = (
        np.stack(
            [
                np.bincount(n, x.ravel(), minlength=256) / cnt
                for x in orig.transpose(2, 0, 1)
            ],
            1,
        )
        .round()
        .astype("i")
    )
    lut = ((co[:, 0] << 11) | (co[:, 1] << 6) | (co[:, 2] << 1) | 1).astype(">u2")
    r, ctx = ranks(a)
    h = np.bincount((ctx.astype(int) * 256 + r).ravel(), minlength=5120).reshape(
        20, 256
    )
    return lut, r, ctx, h, ((orig - co[a]) ** 2).sum(), a


def gallery(r, f, images, add, group):
    budget = 2083120
    sectors = struct.unpack_from("<66I", r, 0x3C048)

    def read(i):
        f.seek(sectors[i] * 512)
        raw = f.read((sectors[i + 1] - sectors[i]) * 512)
        v = (
            np.frombuffer(raw, "u1", (len(raw) - 4) // 3 * 3, 4)
            .reshape(-1, 3)
            .astype("i")
        )
        p = np.repeat(v[:, 1] * 256 + v[:, 2], v[:, 0] + 1)[:76800].reshape(240, 320)
        return (((p & 31) << 11) | ((p & 992) << 1) | ((p >> 9) & 62) | 1).astype("u2")

    pics = np.stack([read(i) for i in images])
    opts = []
    for i, p in enumerate(pics):
        a, c = quant(p)
        opts.append([option(p, a, c, k) for k in (1, 12, 21)])
        if i % 8 == 7:
            print(f"Story art {i+1}/64", flush=True)

    def freq(h):
        target = h * 8192 / h.sum(1)[:, None]
        f = np.maximum(1, np.floor(target)).astype(int)
        for a, b in zip(f, target):
            while a.sum() > 8192:
                a[np.argmax(np.where(a > 1, (a - b) / a, -1))] -= 1
            while a.sum() < 8192:
                a[np.argmax(b - a)] += 1
        return f

    def encode_ans(r, ctx, f):
        c = f.cumsum(1) - f
        state = 1 << 23
        buf = bytearray()
        for n, base in zip(
            f[ctx, r].ravel()[::-1].tolist(), c[ctx, r].ravel()[::-1].tolist()
        ):
            while state >= n << 18:
                buf.append(state & 255)
                state >>= 8
            state = ((state // n) << 13) + state % n + base
        return struct.pack(">I", state) + buf[::-1]

    def size(h, f):
        return (h * (13 - np.log2(f))).sum() / 8

    def choose(m):
        candidates = [
            min(choices, key=lambda x: x[4] + m * size(x[3], F)) for choices in opts
        ]
        f = freq(sum(x[3] for x in candidates))
        return candidates, f, sum(size(x[3], f) + 512 + 20 for x in candidates) + 10240

    F = freq(sum(x[1][3] for x in opts))
    lo, hi = 0, 50
    for j in range(13):
        m = (lo + hi) / 2
        candidates, f, n = choose(m)
        if n > budget - 512:
            lo = m
        else:
            hi = m
    candidates, f, n = choose(hi)
    start = add(f.astype(">u2").tobytes())
    items = []
    for lut, r, ctx, h, e, a in candidates:
        raw = lut.tobytes() + encode_ans(r, ctx, f)
        assert len(raw) < 0x18000
        items.append((add(raw), len(raw), 1))
    group(b"", items)
    return start
