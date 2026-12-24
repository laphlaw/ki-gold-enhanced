"""Read only the approved input revisions. Never extract arbitrary ZIP members."""

import hashlib, struct, subprocess, shutil, zipfile, zlib
from pathlib import Path
import build_ki2_stage_pack as ki2


def chips(source, dest):
    dest.mkdir()
    required = dict(ki2.ROMS)
    pending = set(required)

    def take(name, data):
        if len(data) == 524288 and hashlib.sha1(data).hexdigest() == required[name]:
            (dest / name).write_bytes(data)
            pending.discard(name)

    if source.is_dir():
        for p in source.iterdir():
            name = p.name.lower()
            if name in pending and p.is_file() and p.stat().st_size == 524288:
                take(name, p.read_bytes())
    else:
        with zipfile.ZipFile(source) as z:
            for i in z.infolist():
                name = Path(i.filename).name.lower()
                if name in pending and i.file_size == 524288:
                    take(name, z.read(i))
    if pending:
        raise ValueError(
            "Missing or incorrect KI2 v1.4 chips (" + ", ".join(sorted(pending)) + ")"
        )


def chd4(source, dest):
    """Stream the original standalone v4 zlib hard disk, including mini/self hunks."""
    with source.open("rb") as f, dest.open("w+b") as out:
        h = f.read(108)
        if len(h) != 108 or struct.unpack_from(">8sIIIIIQ8xI", h) != (
            b"MComprHD",
            108,
            4,
            0,
            2,
            111737,
            ki2.DISK_BYTES,
            4096,
        ):
            raise ValueError(
                "Expected the standard KI2 v4 CHD. For other CHDs use chdman extracthd."
            )
        table = f.read(111737 * 16)
        for i, (off, _, n, high, typ) in enumerate(struct.iter_unpack(">QIHBB", table)):
            if typ == 3:
                block = struct.pack(">Q", off) * 512
            elif typ == 4 and off < i:
                out.seek(off * 4096)
                block = out.read(4096)
                out.seek(i * 4096)
            elif typ in (1, 2) and high == 0 and 0 < n <= 4096:
                f.seek(off)
                block = f.read(n)
                if typ == 1:
                    block = zlib.decompressobj(-15).decompress(block, 4097)
            else:
                raise ValueError("Unsupported CHD hunk. Supply a raw disk.")
            if len(block) != 4096:
                raise ValueError("Damaged CHD data")
            out.write(block)
        out.truncate(ki2.DISK_BYTES)


def disk(source, work):
    with source.open("rb") as f:
        header = f.read(16)
    raw = source
    if header.startswith(b"MComprHD"):
        raw = work / "disk.raw"
        if header[12:16] == bytes.fromhex("00000004"):
            chd4(source, raw)
        elif shutil.which("chdman"):
            subprocess.run(["chdman", "extracthd", "-i", source, "-o", raw], check=True)
        else:
            raise ValueError("This CHD needs chdman. Use the v4 CHD or a raw disk.")
    with raw.open("rb") as f:
        if (
            raw.stat().st_size != ki2.DISK_BYTES
            or hashlib.file_digest(f, "sha1").hexdigest() != ki2.DISK_SHA1
        ):
            raise ValueError("Expected the KI2 v1.4 disk, SHA-1 " + ki2.DISK_SHA1)
    return raw
