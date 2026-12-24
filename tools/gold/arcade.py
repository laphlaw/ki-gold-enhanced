#!/usr/bin/env python3
"""Extract KI2 v1.4 victories and character selection art."""

from pathlib import Path
import struct
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/assets"))

import build_ki2_stage_pack as ki2  # noqa: E402


def victory(ram, disk, clip):
    # 0x88028dd8 uses the winner ID directly. Endings add 15 at 0x880295dc.
    # 0x8802bbc0 reads the movie ID, 0x8802c360 loads the sector range.
    movie = ram[0x3B7F4 + clip.arcade_id * 16]
    sector, count = struct.unpack_from("<II", ram, 0x3C2A8 + movie * 16)
    with disk.open("rb") as f:
        f.seek(sector * ki2.SECTOR)
        stream = f.read(count * ki2.SECTOR)
    if len(stream) != count * ki2.SECTOR or stream[:3] != struct.pack(
        "<BH", 3, len(clip.holds)
    ):
        raise ValueError("Unexpected KI2 victory stream")
    # Quantization source at 0x8802e2ac, coefficient positions at 0x8802ea08.
    return ram[0x3D710:0x3D790] + ram[0x2FC00:0x2FC40] + stream


def build_decoder(work, flags=()):
    # runtime/movie.c includes a generated KI1 sound schedule. Its frame decoder
    # doesn't use sound. Supply an unreachable sentinel for this isolated build.
    header = work / "build/generated/victory_audio_data.h"
    header.parent.mkdir(parents=True, exist_ok=True)
    header.write_text(
        "static const struct { unsigned character, frame, command; } "
        "ki_victory_audio[] = {{~0u, 0, 0}};\n"
    )
    exe = work / "decode"
    subprocess.run(
        [
            "cc",
            *flags,
            "-std=c11",
            "-O2",
            "-I",
            work,
            "-I",
            ROOT,
            Path(__file__).with_name("decode.c"),
            ROOT / "runtime/movie.c",
            "-o",
            exe,
        ],
        check=True,
    )
    return exe
