import struct

BASE = 0x88000000


def blend(src, dst, coverage):
    if coverage == 4:
        return src
    if coverage == 1:
        return ((src & 0x739C) >> 2) + dst - ((dst & 0x739C) >> 2)
    if coverage == 2:
        return ((src & 0x7BDE) + (dst & 0x7BDE)) >> 1
    if coverage == 3:
        return src - ((src & 0x739C) >> 2) + ((dst & 0x739C) >> 2)
    return dst


def decode(ram, address, palette):
    p = address - BASE
    ox, oy, raw_w, h = struct.unpack_from("<hhhh", ram, p)
    p += 8
    w = raw_w + 2
    colors = [0] * (w * h)
    coverage = bytearray(w * h)
    overlays = []
    runs = []

    def write(x, y, c, a):
        assert 0 <= x < w and 0 <= y < h, (address, x, y, w, h)
        i = y * w + x
        if coverage[i]:
            overlays.append((x, y, c, a))
        else:
            colors[i] = c
            coverage[i] = a

    for row in range(h):
        end = p + ram[p]
        p += 1
        x = 1
        while p < end:
            flags, skip, n = ram[p : p + 3]
            x += skip
            assert n > 0
            cs = [
                (struct.unpack_from("<H", ram, 0x90100 + palette * 256 + c)[0] & 0x7FFF)
                for c in ram[p + 3 : p + 3 + n]
            ]
            assert all(c < 0x8000 for c in cs)
            y = h - 1 - row
            if flags & 6:
                write(x - 1, y, cs[0], (flags >> 1) & 3)
            for j, c in enumerate(cs):
                write(x + j, y, c, 4)
            if flags & 0x30:
                write(x + n, y, cs[-1], (flags >> 4) & 3)
            runs.append((row, x - 1, skip, n, flags))
            x += n
            p += n + 3
        assert p == end
    return dict(
        address=address,
        origin_x=ox + 1,
        origin_y=oy,
        width=w,
        height=h,
        raw_width=raw_w,
        raw_bytes=p - (address - BASE),
        colors=colors,
        coverage=coverage,
        overlays=overlays,
        runs=runs,
    )
