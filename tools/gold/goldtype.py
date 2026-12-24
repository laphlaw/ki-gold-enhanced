import struct, numpy as np
from PIL import Image, ImageDraw
import zlib


def load(rom):
    """Recover the menu glyph display lists from the two raw DEFLATE streams.
    Read the unpack arguments from Rev B's initializer, 0x801aef3c onward.
    Only the alphabet, numerals and punctuation used in captions are needed.
    """
    global b
    mesh.clear()
    menu = zlib.decompress(rom[0xAB5872:], -15)
    data = zlib.decompress(rom[0xA6AA62:], -15)
    b = bytearray(0x300000)
    b[0x1ACB20 : 0x1ACB20 + len(menu)] = menu
    wanted = {struct.unpack_from(">I", b, 0x2829E0 + i * 8)[0] for i in range(59)} - {0}
    off = 0
    regs = [0] * 32
    for addr in range(0x1AEF3C, 0x1B03B8, 4):
        word = struct.unpack_from(">I", b, addr)[0]
        op = word >> 26
        src, dst = word >> 21 & 31, word >> 16 & 31
        imm = word & 65535
        if op == 15:
            regs[dst] = imm << 16
        if op == 9:
            regs[dst] = regs[src] + (imm ^ 32768) - 32768
        if word >> 16 == 0x2610:
            off += imm
        if word >> 16 == 0x2606:
            vertex = off + imm
        if op == 43 and src == 29 and imm == 24:
            dest = regs[dst]
        if word != 0x0C00BF9F or dest not in wanted:
            continue
        wanted.remove(dest)
        base = dest - 0x80000000
        pos = off
        coords = []
        while pos < vertex:
            flag = data[pos] >> 6
            if flag == 0:
                assert data[pos + 1] == 184
                break
            if flag == 2:
                a, c = data[pos : pos + 2]
                coords.append((a & 15, c >> 4, c & 15))
                pos += 2
            elif flag == 3:
                idx = ((data[pos] & 63) << 8) | data[pos + 1]
                coords.append(idx)
                pos += 3
            else:
                raise ValueError("Unexpected glyph command")
        count = regs[7]
        points = []
        pos = vertex
        xyz = [0, 0, 0]
        for _ in range(count):
            mask = int.from_bytes(data[pos : pos + 2], "big")
            pos += 2
            for j in range(3):
                mode = mask >> (2 * j) & 3
                if mode:
                    width = 2 if mode == 3 else 1
                    xyz[j] -= int.from_bytes(
                        data[pos : pos + width], "big", signed=True
                    )
                    pos += width
            pos += 2 * ((mask >> 6) & 3).bit_count() + ((mask >> 8) & 15).bit_count()
            points.append(tuple(xyz[:2]))
        tris = []
        for cmd in coords:
            if isinstance(cmd, int):
                start = cmd
            else:
                tris.append([points[start + i] for i in cmd])
        mesh[dest] = tris
    if wanted:
        raise ValueError(f"Missing glyphs {wanted}")


mesh = {}


def shapes(c):
    p, w = struct.unpack_from(">If", b, 0x2829E0 + (ord(c) - 32) * 8)
    return (mesh[p], w) if p else ([], 1.5)


from PIL import ImageFilter


def page_image(lines, story):
    scale = 4
    im = Image.new("L", (344 * scale, 132 * scale))
    draw = ImageDraw.Draw(im)
    for k, line in enumerate(lines):
        glyphs = [shapes(c) for c in line]
        assert all(t or c == " " for c, (t, w) in zip(line, glyphs)), line
        col = 0 if story else (k % 2) * 158
        y = 13 + (k * 26 if story else k // 2 * 32)
        x = 3 + col
        spacing = min(
            7.65, (338 if story else 181 if col else 150) / sum(w for t, w in glyphs)
        )
        for t, w in glyphs:
            for tri in t:
                draw.polygon(
                    [
                        (
                            round((x + (w / 2 + u / 20) * spacing) * scale),
                            round((y - v * 0.465) * scale),
                        )
                        for u, v in tri
                    ],
                    fill=255,
                )
            x += w * spacing
    im = im.resize((344, 132), Image.Resampling.LANCZOS)
    gray = np.asarray(im, dtype="u2") >> 3
    visible = np.asarray(im.filter(ImageFilter.MaxFilter(5))) > 40
    return (gray * 2114 + visible).astype(">u2")
