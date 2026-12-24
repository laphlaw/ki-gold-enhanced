"""KI2 v1.4 attract reel and post-ending decision trees for Gold Rev B."""

import struct
from PIL import Image, ImageDraw
import numpy as np
from victories import VICTORIES

VICTORY_COLORS = 152
COLORS = 56
ART = 160


def extra(r, f, encode, add, group, report):
    # Follow the two possible results at each KI2 story node.
    def ptr(off):
        return struct.unpack_from("<I", r, off)[0] & 0x3FFFF

    def paths(off):
        if not off:
            return [()]
        flag, image, text = r[off : off + 3]
        children = list(dict.fromkeys([ptr(off + 8), ptr(off + 4)]))
        return [
            (((image, text),) if text != 255 else ()) + tail
            for child in children
            for tail in paths(child)
        ]

    routes = [paths(ptr(0x37DC0 + 4 * v.arcade_id)) for v in VICTORIES]
    images = sorted({i for ps in routes for p in ps for i, t in p})
    captions = {t: i for ps in routes for p in ps for i, t in p}
    assert (
        len(images) == 64
        and len(captions) == 74
        and all(captions[t] == i for ps in routes for p in ps for i, t in p)
    )
    # 88015088 reads count-minus-one, color high, color low. Runs cross rows.
    from artwork import gallery

    freq = gallery(r, f, images, add, group)
    masks = []
    for t in sorted(captions):
        at = ptr(0x3820C + 4 * t)
        lines = []
        pos = at + 3
        for j in range(r[at]):
            end = r.index(0, pos + 2)
            lines.append(r[pos + 2 : end].decode("ascii").strip())
            pos = end + 1
        mask = render(lines, encode)
        masks.append(
            (add(mask + bytes(8)), images.index(captions[t]) << 16 | len(mask), 1)
        )
    group(b"", masks)
    report.append(
        dict(name="Stories", images=images, caption_ids=sorted(captions), routes=routes)
    )

    def arr(rows):
        return "{" + ",".join(map(str, rows)) + "}"

    data = arr(
        arr(
            arr(sorted(captions).index(t) + 1 for i, t in p) if p else "{0}" for p in ps
        )
        for ps in routes
    )
    options = f"#define VICTORY_COLORS {VICTORY_COLORS}\n"
    return options + f"""#define CINEMA 1

    #define STORY_IMAGES 32
    #define STORY_MASKS 33
    #define ART_FREQ {freq}
    static const unsigned char routes[11][8][5]={data};
    static const unsigned char variants[]={arr(len(ps) for ps in routes)};
    """


from goldtype import shapes
from functools import lru_cache


@lru_cache(None)
def glyph(c):
    if c == "-":
        return [[(-12, -3), (12, -3), (12, 3), (-12, 3)]], 1.6
    if c == "?":
        return [
            [
                (-15, 10),
                (-9, 18),
                (10, 18),
                (15, 13),
                (15, 3),
                (4, -4),
                (4, -7),
                (-5, -7),
                (-5, 0),
                (6, 7),
                (6, 11),
                (-5, 11),
                (-7, 7),
                (-15, 7),
            ],
            [(-5, -11), (4, -11), (4, -18), (-5, -18)],
        ], 2.0
    return shapes(c)


def render(lines, encode):
    im = Image.new("L", (2560, 576))
    d = ImageDraw.Draw(im)
    for j, line in enumerate(lines):
        parts = [glyph(c) for c in line]
        total = sum(w for _, w in parts)
        spacing = min(7.3, 592 / total)
        x = (640 - total * spacing) / 2
        y = 116 - 20 * (len(lines) - 1 - j)
        for tris, w in parts:
            for tri in tris:
                d.polygon(
                    [
                        (
                            round((x + (w / 2 + u / 20) * spacing) * 4),
                            round((y - v * 0.36) * 4),
                        )
                        for u, v in tri
                    ],
                    255,
                )
            x += spacing * w
    a = np.array(im.resize((640, 144), Image.Resampling.LANCZOS)) >= 112
    yy, xx = np.where(a)
    assert xx.min() > 3 and xx.max() < 636 and yy.min() > 2 and yy.max() < 141
    return encode(np.packbits(a))
