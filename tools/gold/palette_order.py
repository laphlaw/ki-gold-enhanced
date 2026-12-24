"""Preserve the reference encoder's choice between equidistant palette entries.

SciPy's native tree partitions differ across standard C++ libraries. The log
stores only ambiguity positions and the winner's index, never RGB values.
"""

import hashlib, struct, zlib
from pathlib import Path
import numpy as np
from scipy.spatial import cKDTree

_stream = None
_record = None
_pos = 0


def record():
    global _record, _stream
    _stream = None
    _record = bytearray()


def begin(path):
    global _stream, _pos, _record
    _record = None
    _stream = zlib.decompress(Path(path).read_bytes())
    _pos = 0


def finish(path=None):
    if _record is not None:
        Path(path).write_bytes(zlib.compress(_record, 9))
    if _stream is not None and _pos != len(_stream):
        raise ValueError("Unused palette decisions")


def nearest(centers, points):
    global _pos
    tree = cKDTree(centers)
    result = tree.query(points)[1]
    if _record is not None:
        pair = tree.query(points, k=2)[0]
        where = np.flatnonzero(abs(pair[:, 0] - pair[:, 1]) < 1e-10)
        _record.extend(struct.pack("<I", len(where)))
        _record.extend(where.astype("<u2").tobytes())
        _record.extend(result[where].astype("u1").tobytes())
        _record.extend(hashlib.sha256(result.astype("u1").tobytes()).digest()[:8])
    elif _stream is not None:
        n = struct.unpack_from("<I", _stream, _pos)[0]
        _pos += 4
        where = np.frombuffer(_stream, "<u2", n, _pos)
        _pos += 2 * n
        winners = np.frombuffer(_stream, "u1", n, _pos)
        _pos += n
        if n:
            d = points[where] - centers[winners]
            best = points[where] - centers[result[where]]
            if not np.allclose(
                (d * d).sum(axis=1), (best * best).sum(axis=1), rtol=1e-11, atol=1e-9
            ):
                raise ValueError(f"Palette distance mismatch at decision {_pos}")
            result[where] = winners
        if (
            hashlib.sha256(result.astype("u1").tobytes()).digest()[:8]
            != _stream[_pos : _pos + 8]
        ):
            raise ValueError(f"Palette ordering mismatch at decision {_pos}")
        _pos += 8
    return result


def portable():
    return _stream is not None or _record is not None


def select(block, values, norm):
    """Use a fixed accumulation order for nearly identical portrait shades."""
    global _pos
    exact = norm - 2 * np.einsum("ik,jk->ij", block, values, dtype="f8", optimize=False)
    result = exact.argmin(axis=1)
    if _record is not None:
        ref = (norm - 2 * (block @ values.T)).argmin(axis=1)
        where = np.flatnonzero(ref != result)
        _record.extend(struct.pack("<H", len(where)))
        _record.extend(where.astype("<u2").tobytes())
        _record.extend(ref[where].astype("u1").tobytes())
        return ref
    n = struct.unpack_from("<H", _stream, _pos)[0]
    _pos += 2
    where = np.frombuffer(_stream, "<u2", n, _pos)
    _pos += 2 * n
    winners = np.frombuffer(_stream, "u1", n, _pos)
    _pos += n
    if n and (exact[where, winners] - exact[where, result[where]]).max() > 0.1:
        raise ValueError("Unexpected select color ordering")
    result[where] = winners
    return result
