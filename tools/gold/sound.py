"""Offline conversion of matching KI2 audio to Gold's native sample and sequence formats."""

import ctypes as c
import math
import struct
import numpy as np
from scipy.signal import resample_poly

FX = 0x9AF4A0
DATA = 0x9B9AC0


def word(b, i):
    return struct.unpack_from(">I", b, i)[0]


def half(b, i):
    return struct.unpack_from(">H", b, i)[0]


def append(buf, s):
    buf.extend(bytes(-len(buf) % 16))
    offset = len(buf)
    buf.extend(s)
    return offset


def put(buf, i, v):
    struct.pack_into(">I", buf, i, v)


def resample(y, rate):
    if rate == 31250:
        return y
    div = math.gcd(31250, rate)
    return resample_poly(y, rate // div, 31250 // div)


def aligned_shorts(count):
    """vadpcm_vector requires 16-byte alignment, including the decoder state."""
    storage = np.zeros(count * 2 + 15, dtype=np.uint8)
    offset = -storage.ctypes.data % 16
    return storage[offset : offset + count * 2].view(np.int16)


class Codec:
    def __init__(self, lib):
        self.lib = c.CDLL(str(lib.resolve()))
        self.lib.vadpcm_encode.argtypes = [
            c.c_void_p,
            c.c_void_p,
            c.c_size_t,
            c.c_void_p,
            c.c_void_p,
            c.c_void_p,
        ]
        self.lib.vadpcm_decode.argtypes = [
            c.c_int,
            c.c_int,
            c.c_void_p,
            c.c_void_p,
            c.c_size_t,
            c.c_void_p,
            c.c_void_p,
        ]

    def decode(self, book, block):
        count = word(book, 4)
        lut = aligned_shorts(16 * count)
        lut[:] = np.frombuffer(book, ">i2", 16 * count, 8)
        state = aligned_shorts(8)
        frames = len(block) // 9
        q = np.zeros(frames * 16, dtype=np.int16)
        if self.lib.vadpcm_decode(
            count,
            2,
            lut.ctypes.data,
            state.ctypes.data,
            frames,
            q.ctypes.data,
            block,
        ):
            raise ValueError("Invalid VADPCM")
        return q.astype(float)

    def encode(self, y, count=4):
        y = np.pad(y, (0, -len(y) % 16))
        n = len(y) // 16
        z = np.clip(np.rint(y), -32768, 32767).astype(np.int16)
        params = (c.c_int * 4)(count, 0, -8, 7)
        table = aligned_shorts(count * 16)
        out = c.create_string_buffer(n * 9)
        if self.lib.vadpcm_encode(
            params, table.ctypes.data, n, out, z.ctypes.data, None
        ):
            raise ValueError("VADPCM encoding failed")
        book = struct.pack(">II", 2, count) + table.astype(">i2").tobytes()
        q = self.decode(book, out.raw)
        if not np.std(q):
            raise ValueError("Silent recording")
        return book, out.raw + bytes(len(out) % 2), q
