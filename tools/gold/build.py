"""Patch a local Gold USA Rev 2 dump with KI2 victories, animated select and fighter art."""

import ctypes
from pathlib import Path
import struct
import subprocess
import sys

import numpy as np

import portrait
from victories import VICTORIES

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/assets"))
BASE = "f80cae340efadf5725cd0f75441addb9186be9860267595be2b4a2d317b05f8a"
MASK = 0xFFFFFFFF
CODE_SIZE = 0x6000


def checksum(rom):
    # USA Rev 2 uses the 6102 boot checksum over the first MiB after IPL3.
    a = b = c = d = e = f = 0xF8CA4DDC
    for (x,) in struct.iter_unpack(">I", rom[0x1000:0x101000]):
        b += (a + x) >> 32
        a = (a + x) & MASK
        c ^= x
        n = x & 31
        rotated = ((x << n) | (x >> (32 - n))) & MASK
        d = (d + rotated) & MASK
        e ^= rotated if e > x else a ^ x
        f = (f + (x ^ d)) & MASK
    return struct.pack(">II", a ^ b ^ c, d ^ e ^ f)


def append_block(packed, raw, lib):
    buf = ctypes.create_string_buffer(len(raw) + 4096)
    size = lib.LZ4_compress_HC(raw, buf, len(raw), len(buf), 6)
    check = ctypes.create_string_buffer(len(raw))
    if (
        not size
        or lib.LZ4_decompress_safe(buf, check, size, len(raw)) != len(raw)
        or check.raw != raw
    ):
        raise ValueError("LZ4 round-trip failed")
    packed.extend(buf.raw[:size])
    packed.extend(bytes(8 + (-(size + 8) % 16)))
    return size


def pack(directory, header, rom, lib):
    # Only the select portraits are stored here. Video has its own index.
    packed = bytearray()
    source = (directory / "roster.select").read_bytes()
    start = len(packed)
    poses = []
    masks = []
    palettes = bytearray()
    for clip, frames in zip(
        VICTORIES, portrait.textures(source, rom, palettes, True), strict=True
    ):
        if len({frame.tobytes() for frame in frames}) != 10:
            raise ValueError(f"Expected ten distinct poses for {clip.name}")
        tiles = frames.reshape(10, 17, 16, 12, 16).any(axis=(0, 2, 4))
        rows = tiles @ (1 << np.arange(12))
        masks.append("{" + ",".join(map(str, rows)) + "}")
        for frame in frames:
            offset = len(packed) - start
            size = append_block(packed, frame.tobytes(), lib)
            poses.append(f"{{{offset}, {size}}}")
    config = ""
    if palettes is not None:
        count = len(VICTORIES)
        if len(palettes) != count * 10 * 512:
            raise ValueError("Incomplete selection palette set")
        config = f"#define SELECT_PALETTES {len(packed) - start}\n#define PALETTE_FIGHTERS {count}\n"
        packed.extend(palettes)
    address = len(rom) + CODE_SIZE + start
    size = len(packed) - start
    print(f"Selection: {len(poses)} poses, {size} packed bytes")
    header.write_text(
        config
        + f"enum {{ SELECT_ROM = {address}, SELECT_SIZE = {size} }};\n"
        + "static const unsigned short tiles[][17] = {\n"
        + ",\n".join(masks)
        + "};\nstatic const struct { unsigned offset, size; } poses[] = {\n"
        + ",\n".join(poses)
        + "};\n"
    )
    return packed


def payload(directory, diagnostic, select_demo, *, native=False):
    elf = directory / "player.elf"
    out = directory / "player.bin"
    script = directory / "layout.ld"
    script.write_text("""SECTIONS {
        . = 0x80400000;
        .player : { *(.entry) *(.text*) *(.rodata*) *(.data*) }
        /DISCARD/ : { *(.MIPS.abiflags) *(.reginfo) *(.comment) *(.pdr) }
    }""")
    subprocess.run(
        [
            "mips64-elf-gcc",
            "-march=vr4300",
            "-mabi=32",
            "-G0",
            "-mno-abicalls",
            "-fno-pic",
            "-ffreestanding",
            "-nostdlib",
            *(
                ["-O3", "-fno-strict-aliasing", "-fno-unroll-loops"]
                if native
                else ["-Os"]
            ),
            "-Wall",
            "-Werror",
            "-I",
            directory,
            f"-DDEMO={int(diagnostic)}",
            f"-DSELECT_DEMO={int(select_demo)}",
            "-T",
            script,
            ROOT / "player/player.c",
            ROOT / "platform/n64/src/frontend/media/media_lz4.S",
            "-o",
            elf,
        ],
        check=True,
    )
    subprocess.run(
        ["mips64-elf-objcopy", "-O", "binary", "-j", ".player", elf, out], check=True
    )
    code = out.read_bytes()
    if len(code) > CODE_SIZE:
        raise ValueError(f"Player exceeds reserved space at {len(code)} bytes")
    return code.ljust(CODE_SIZE, b"\0")


def finalize(rom):
    # Branch after the main overlay inflates. Stock 4 MiB path enters the
    # game directly. The 8 MiB path uses six words of entry-point padding
    # to call Gold's synchronous PI read and tail-call the loaded player.
    struct.pack_into(
        ">8I",
        rom,
        0x11CC,
        0x3C088000,
        0x8D080318,
        0x3C090080,
        0x1109FF96,
        0x3C0400C0,
        0x08003E58,
        0,
        0,
    )
    struct.pack_into(
        ">6I",
        rom,
        0x1034,
        0x3C058040,
        0x0C0001D0,
        0x24060000 | CODE_SIZE,
        0x08100000,
        0,
        0,
    )
    rom[16:24] = checksum(rom)
    rom.extend(bytes(-len(rom) % 0x10000))
    if len(rom) > 63 * 1024 * 1024:
        raise ValueError(f"Exceeds SummerCart menu budget at {len(rom)} bytes")
