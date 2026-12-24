"""Quantize RGB555 frames for the N64 CI8 texture path before LZ4 compression."""

import numpy as np
from palette_order import nearest

COLORS = 112


# Seed with the most frequent colors, then refine weighted by pixel count.
def pal(p, n):
    hist = np.bincount(p.ravel(), minlength=65536)
    v = np.nonzero(hist)[0]
    col = (v[:, None] >> [11, 6, 1]) & 31
    # Complex keys select NumPy’s scalar quicksort even on AVX2 and AVX512 hosts.
    # Equal frequencies must keep the reference order for every palette.
    ix = np.argsort((-hist[v]).astype(np.complex128))[:n]
    centers = col[ix].astype(float)
    for _ in range(4):
        z = nearest(centers, col)
        centers = np.stack(
            [np.bincount(z, hist[v] * row, minlength=n) for row in col.T], axis=1
        ) / np.maximum(1, np.bincount(z, hist[v], minlength=n)[:, None])
    lut = np.zeros(65536, "u1")
    lut[v] = nearest(centers.round(), col)
    return lut[p], centers


def build(p, n):
    a, cent = pal(p, n)
    rgb = cent.round().astype("i")
    lut = ((rgb[:, 0] << 11) | (rgb[:, 1] << 6) | (rgb[:, 2] << 1) | 1).astype(">u2")
    orig = ((p[..., None] >> np.array([11, 6, 1], dtype="u2")) & 31).astype("i")
    err = ((orig - rgb[a]) ** 2).sum(2)
    # Favor compressible runs within five squared RGB555 units of nearest.
    for d in (0, 1):
        b = np.roll(a, 1, axis=d)
        dist = ((orig - rgb[b]) ** 2).sum(2)
        a = np.where((dist <= err + 5) & (p != 1), b, a)
    return lut, a


def indexed(p, encode, colors=COLORS):
    lut, a = build(p, colors)
    return lut.tobytes() + encode(a)


def victory_hq(p, original, encode, colors):
    """Fit each stored index to its source RGB555 pixels after run merging."""
    _, indices = build(p, colors)
    n = indices.ravel()
    counts = np.maximum(1, np.bincount(n, minlength=colors))
    lut = np.ones(colors, dtype=">u2")
    for channel, shift in enumerate((11, 6, 1)):
        sums = np.bincount(n, (original[..., channel] >> 3).ravel(), minlength=colors)
        lut |= np.rint(sums / counts).astype("u2") << shift
    return lut.tobytes() + encode(indices)
