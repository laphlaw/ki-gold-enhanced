"""Build retail Gold with animated selection and voiced KI2 victories and endings."""

from pathlib import Path
import ctypes, struct
import numpy as np
from PIL import Image
import sys
import subprocess, ctypes.util
import movie_sound as m
import build

from victories import VICTORIES


def library():
    if hasattr(sys, "ki_cli"):
        return ctypes.CDLL(
            str(
                sys.ki_cli
                / "bin"
                / ("codec.dll" if sys.platform == "win32" else "codec.so")
            )
        )
    if getattr(sys, "frozen", False):
        return ctypes.CDLL(str(Path(sys._MEIPASS) / "bin/liblz4.dylib"))
    return ctypes.CDLL(
        ctypes.util.find_library("lz4") or "/opt/homebrew/lib/liblz4.dylib"
    )


lib = library()
buf = ctypes.create_string_buffer(160000)


def encode(f):
    s = f.tobytes()
    n = lib.LZ4_compress_HC(s, buf, len(s), 160000, 12)
    assert n > 0
    return buf.raw[:n]


def pack(img):
    v = img.astype("uint16") >> 3
    pix = v[..., 0] << 11 | v[..., 1] << 6 | v[..., 2] << 1 | 1
    counts = np.bincount(pix.ravel(), minlength=65536)
    best = np.arange(65536)
    for bit in (2, 64, 2048):
        other = best[np.arange(65536) ^ bit]
        best = np.where(
            (counts[other] > counts[best])
            | ((counts[other] == counts[best]) & (other < best)),
            other,
            best,
        )
    return best.astype(">u2")[pix]


def assemble(args, d, exe, program):
    r = bytearray(args.rom.read_bytes())
    from cinema import VICTORY_COLORS, COLORS
    from hybrid_palette import indexed, victory_hq

    with args.disk.open("rb") as disk:
        for v in VICTORIES:
            i = v.arcade_id
            movie = program[0x3B7F4 + 16 * (i + 15)]
            a, n = struct.unpack_from("<II", program, 0x3C2A8 + movie * 16)
            disk.seek(a * 512)
            stream = (
                program[0x3D710:0x3D790] + program[0x2FC00:0x2FC40] + disk.read(n * 512)
            )
            (d / f"{i}.rgb").write_bytes(
                subprocess.run(
                    [exe], input=stream, stdout=subprocess.PIPE, check=True
                ).stdout
            )
    for id, v in enumerate(VICTORIES * 2):
        print(f"Encoding movie {id+1}/22: {v.name}", flush=True)
        end = id >= 11
        i = v.arcade_id
        path = d / f"{i}.rgb" if end else d / (v.name + ".rgb")
        imgs = np.fromfile(path, "u1").reshape(-1, 240, 320, 3)
        if end:
            imgs = np.stack(
                [
                    np.asarray(
                        Image.fromarray(x[:208]).resize(
                            (208, 136), Image.Resampling.LANCZOS
                        )
                    )
                    for x in imgs
                ]
            )
        frames = pack(imgs)
        if end:
            frames = np.pad(
                frames, ((0, 0), (12, 12), (0, 0)), constant_values=1
            ).astype(">u2")
        out = bytearray()
        for j, f in enumerate(frames):
            if not end:
                data = victory_hq(f, imgs[j], encode, VICTORY_COLORS)
            else:
                data = indexed(f, encode, COLORS)
            out.extend(struct.pack(">I", len(data)) + data)
        (d / f"{id}.blocks").write_bytes(out)

    print("Building 110 select poses and their palettes...", flush=True)
    packed = build.pack(d, d / "base.h", r, lib=lib)
    head = (d / "base.h").read_text()
    r.extend(bytes(0x6000))
    r.extend(packed)
    print("Converting arcade audio for Gold’s mixer...", flush=True)
    q = []
    ctl, length = m.bank(r, d, args.chips, program, args.codec, q)
    from native_pack import pack_native

    head += f"#define MOVIE_BANK {ctl}\n#define MOVIE_BANK_SIZE {length}\n"
    with args.disk.open("rb") as disk:
        head += pack_native(r, program, disk, encode, q, d, COLORS)
    (d / "frames.h").write_text(head)

    return r
