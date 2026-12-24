"""Pack KI2 v1.4 streams, frame seeks, profiles and precomputed decoder tables."""

import struct
import re

import numpy as np

from victories import VICTORIES
from movie_sound import timings


def pack_native(rom, r, f, encode, report, directory, colors):
    def add(data):
        off = len(rom)
        rom.extend(data)
        rom.extend(bytes(-len(rom) % 16))
        return off

    records = bytearray()
    clips = []
    meta = []

    def group(t, items):
        assert len(t) <= 32768
        meta.append((add(t), len(t)) if t else (0, 0))
        clips.append((len(records) // 12, len(items)))
        elapsed = 0
        for off, size, h in items:
            elapsed += int(h)
            records.extend(struct.pack(">III", off, size, elapsed))

    from cinema import VICTORY_COLORS, extra

    for i in range(22):
        b = (directory / f"{i}.blocks").read_bytes()
        pos = 0
        items = []
        for h in timings(i):
            n = struct.unpack_from(">I", b, pos)[0]
            pos += 4
            data = b[pos : pos + n]
            pos += n
            items.append((add(data + bytes(8)), n, h))
        assert pos == len(b)
        report[i].update(
            count=len(items),
            ticks=sum(map(int, timings(i))),
            indexed_colors=VICTORY_COLORS if i < 11 else colors,
        )
        group(b"", items)

    def rgba(p):
        p = p.astype("u2")
        return (((p & 31) << 11) | ((p & 992) << 1) | ((p >> 9) & 62) | 1).astype(">u2")

    poses = []
    from goldtype import page_image

    def profile(i):
        pages = []
        for j in range(3):
            at = struct.unpack_from("<I", r, 0x3C498 + i * 12 + j * 4)[0] - 0x88000000
            words = r[at + 8 : at + 200].split(b"\xfd")[0]
            runs = re.split(rb"\xfe..", words, flags=re.S)
            lines = [
                w.decode("ascii").replace("a", " LBS").replace("#", '"') for w in runs
            ]
            pages.append(page_image(lines, j))
        return pages

    # 0x880272a4 selects the three text pages and the two 160x120 clips.
    # Pack both palettes together so switching clips costs no extra DMA.
    for v in VICTORIES[:10]:
        i = v.arcade_id
        script = r[0x3C546 + i * 7 : 0x3C546 + i * 7 + 7]
        items = []
        pal = bytearray()
        for ix, k in enumerate(script[1:4:2]):
            a, n, x, y = struct.unpack_from("<4I", r, 0x3C168 + k * 16)
            f.seek(a * 512)
            b = f.read(n * 512)
            pal.extend(rgba(np.frombuffer(b, "<u2", 128)).tobytes())
            for t in np.frombuffer(b, "u1", x * 19200, 256).reshape(-1, 120, 160):
                block = encode((t >> 1) + 128 * ix)
                items.append((add(block + bytes(8)), len(block), 1 << y))
        report.append(
            dict(
                name=v.name,
                attract=True,
                count=len(items),
                ticks=sum(h for _, _, h in items),
                movies=list(script[1:4:2]),
            )
        )
        group(pal, items)
        for page in profile(i):
            part = encode(((page & 1) * 32 + (page >> 11)).astype("u1"))
            assert len(part) < 0x19000
            poses.append((add(part + bytes(8)), len(part)))

    grouptext = lambda rows: ",".join("{%d,%d}" % z for z in rows)
    assert len(poses) == 30 and len(records) == 3508 * 12
    extra_head = extra(r, f, encode, add, group, report)
    poseaddr = add(b"".join(struct.pack(">II", off, n) for off, n in poses))
    index = add(records)
    return extra_head + f"""
    #define HYBRID_COLORS {colors}
#define NATIVE_MOVIES 1
    #define MOVIE_INDEX {index}
    #define MOVIE_INDEX_SIZE {len(records)}
    static const struct {{unsigned first,count;}} clips[]={{{grouptext(clips)}}};
    static const struct {{unsigned rom,size;}} tables[]={{{grouptext(meta)}}};
    #define PORTRAIT_INDEX {poseaddr}
    #define portraits ((const struct ProfileFrame*)0x804ad000)
    typedef struct {{ unsigned rom, size, end; }} MovieFrame;
    #define frames ((const MovieFrame *)0x804a0000)
    """
