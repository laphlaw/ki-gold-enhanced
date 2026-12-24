"""Convert the KI2 select groups to Gold's 192x272 indexed portraits."""

import hashlib
import struct
from typing import NamedTuple
import zlib

import numpy as np

from victories import VICTORIES


class Layout(NamedTuple):
    # Source rectangle in arcade pixels relative to the sprite origin.
    left: int
    width: int
    height: int
    mirror: bool
    # Corresponding KI2 and Gold costume IDs used to match palette indices.
    arcade: tuple[int, ...]
    gold: tuple[int, ...]


# Fit the complete motion envelope to Gold's stills. Keep the origin fixed
# across the loop, including when the arcade trims a different number of rows.
LAYOUT = {
    "jago": Layout(98, 144, 204, False, (0, 1, 2, 4, 5), (7, 6, 4, 1, 2)),
    "combo": Layout(92, 145, 210, True, (0, 1, 2, 3), (0, 5, 3, 6)),
    "spinal": Layout(87, 149, 215, False, (0, 1, 2, 3, 4, 5), (0, 1, 4, 7, 5, 3)),
    "tusk": Layout(101, 168, 237, True, (0, 1, 2, 3, 5), (0, 1, 5, 2, 6)),
    "glacius": Layout(101, 160, 207, False, (0, 1, 2, 3, 4, 5), (0, 1, 6, 2, 3, 4)),
    "fulgore": Layout(112, 181, 239, False, (0, 1, 2, 3, 4, 5), (0, 3, 6, 4, 1, 2)),
    "kimwu": Layout(96, 151, 211, False, (0, 1, 2, 3, 5), (0, 1, 6, 7, 0)),
    "sabrewulf": Layout(80, 140, 245, True, (0, 1, 2, 3, 4, 5), (1, 7, 0, 2, 6, 5)),
    "orchid": Layout(89, 134, 201, True, (0, 1, 2, 3, 4, 5), (5, 3, 4, 2, 3, 7)),
    "maya": Layout(91, 145, 200, True, (0, 1, 2, 3, 4, 5), (3, 2, 1, 6, 5, 7)),
    "gargos": Layout(102, 184, 251, False, (0, 1, 2, 3, 5), (2, 1, 6, 0, 0)),
}
SOURCE_SHA256 = "484238c9bc1c2f02b62a554f53ce822d51edcade7d842efb2e53f18f2ee301cb"


def extract(ram, disk):
    # KI2 v1.4 loads the eleven groups consecutively, aligned to 8 bytes,
    # starting at 8856a348. The runtime pointer table is at 880ffe64.
    data = bytearray()
    with disk.open("rb") as f:
        f.seek(104408904)
        for i in range(len(VICTORIES)):
            start = 0x3B547 + i * 8
            for pal in ram[start : start + 6]:
                data.extend(ram[0x90100 + pal * 256 : 0x90200 + pal * 256])
            header = f.read(8)
            count, size = struct.unpack_from("<HI", header, 2)
            if count != 10 or not 48 < size < 0x90000:
                raise ValueError(f"Unexpected KI2 select group {i}")
            data.extend(header)
            data.extend(f.read(size - 8))
            f.seek(-size % 8, 1)
    if hashlib.sha256(data).hexdigest() != SOURCE_SHA256:
        raise ValueError("Wrong KI2 selection data")
    return data


def color_map(palettes, gold, layout, still):
    # Match each pixel across costumes so skin and metal stay fixed while
    # clothing changes. Bit 7 selects Gold's variable bank of 48 colors.
    src = np.frombuffer(palettes, "<u2").reshape(6, 128)[list(layout.arcade)]
    fixed = np.broadcast_to(gold[0], (len(src), 48))
    dst = np.hstack((fixed, gold[list(layout.gold)]))
    rgb = (src[..., None] >> [0, 5, 10]) & 31
    target = (dst[..., None] >> [11, 6, 1]) & 31
    cost = ((rgb[:, :, None, :] - target[:, None, :, :]) ** 2).sum(axis=(0, 3))
    # Gold also stores unused colors in each bank. Restrict matches
    # to the slots actually drawn in the original portrait.
    slots = np.r_[0:48, 128:176]
    used = np.bincount(still, minlength=256)[slots] > 0
    used[0] = False
    if layout == LAYOUT["maya"]:
        # Maya's bright costume ramp occupies slots 41..46. KI2 has
        # no lime-green variant, so match changing shades by luminance.
        varying = (rgb[3, :, 2] > rgb[3, :, 0] + 2) & (rgb[4, :, 0] > rgb[4, :, 2] + 2)
        ramp = target[:, 89:95, :]
        shade = rgb.mean(axis=(0, 2))
        values = ramp.mean(axis=(0, 2))
        cost[varying] = 1 << 20
        cost[varying, 89:95] = (shade[varying, None] - values) ** 2
    cost[:, ~used] = 1 << 20
    best = cost.argmin(axis=1)
    return np.where(best < 48, best, best + 80).astype("u1")


def poses(group, lookup, layout):
    from decode_fighters import decode

    data = bytearray(0x90200)
    data[: len(group)] = group
    struct.pack_into("<128H", data, 0x90100, *range(128))
    out = np.zeros((10, 272, 192), dtype=np.uint8)
    for frame, offset in zip(out, struct.unpack_from("<10I", group, 8), strict=True):
        sprite = decode(data, 0x88000000 + offset, 0)
        shape = (sprite["height"], sprite["width"])
        colors = lookup[np.array(sprite["colors"]).reshape(shape)]
        colors[np.frombuffer(sprite["coverage"], "u1").reshape(shape) < 2] = 0
        x = np.arange(192) * layout.width // 192 - layout.left + sprite["origin_x"]
        if layout.mirror:
            x = x[::-1]
        y = (
            np.arange(272) * layout.height // 272
            - layout.height
            - 4
            + sprite["origin_y"]
            + shape[0]
        )
        rows = np.flatnonzero((y >= 0) & (y < shape[0]))
        cols = np.flatnonzero((x >= 0) & (x < shape[1]))
        frame[np.ix_(rows, cols)] = colors[np.ix_(y[rows], x[cols])]
    return out


def textures(source, rom, tables_out=None, full_roster=False):
    if hashlib.sha256(source).hexdigest() != SOURCE_SHA256:
        raise ValueError("Wrong KI2 selection data")
    groups = []
    pos = 0
    for _ in VICTORIES:
        start = pos + 1536
        end = start + struct.unpack_from("<I", source, start + 4)[0]
        groups.append((source[pos:start], source[start:end]))
        pos = end
    menu = zlib.decompress(rom[0xAB5872:], -15)
    base = 0x801ACB20
    for i, clip in enumerate(VICTORIES):
        image, palette = struct.unpack_from(
            ">II", menu, 0x801F2E28 - base + i * 140 + 4
        )
        gold = np.frombuffer(
            menu, ">u2", (image - palette) // 2, palette - base
        ).reshape(-1, 48)
        palettes, group = groups[clip.arcade_id]
        layout = LAYOUT[clip.name]
        if tables_out is not None and (full_roster or clip.name == "jago"):
            import select_palette

            frames, tables = select_palette.convert(
                group, palettes, gold, clip.name, layout
            )
            tables_out.extend(tables)
            yield frames
            continue
        still = np.frombuffer(menu, "u1", 192 * 272, image - base)
        yield poses(group, color_map(palettes, gold, layout, still), layout)
