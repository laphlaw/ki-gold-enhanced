#!/usr/bin/env python3
"""KI Gold Enhanced. Build only from the user's local, verified games."""

import argparse, hashlib, sys, shutil, subprocess, tempfile, os
from pathlib import Path
from types import SimpleNamespace

ROOT = Path(__file__).resolve().parent
sys.path[:0] = [str(ROOT / "tools/gold"), str(ROOT / "tools/assets")]
import inputs

TARGET = "bbc0388ddc6a148eb84d9b8feae6004955e6c90f9891e9331cffa25f346953d9"
BASE = "f80cae340efadf5725cd0f75441addb9186be9860267595be2b4a2d317b05f8a"


def sha(data):
    return hashlib.sha256(data).hexdigest()


def verify_gold(path):
    if path.stat().st_size != 12582912 or sha(path.read_bytes()) != BASE:
        raise ValueError(
            "Select a clean Killer Instinct Gold USA Rev 2 (.z64), SHA-256 " + BASE
        )


def rebuild(gold, chips, disk, out):
    from inputs import ki2

    if out.exists() or out.is_symlink():
        raise FileExistsError(
            "Choose a new output file. Existing files are never overwritten."
        )
    if out.suffix.lower() != ".z64":
        raise ValueError("Output must end in .z64")
    if not out.parent.is_dir():
        raise ValueError("Select an existing destination folder")
    print("Checking the KI Gold and KI2 arcade ROMs...", flush=True)
    verify_gold(gold)
    with tempfile.TemporaryDirectory(prefix="ki-gold-") as tmp:
        d = Path(tmp)
        parts = d / "chips"
        inputs.chips(chips, parts)
        print("Verifying the arcade hard disk...", flush=True)
        raw = inputs.disk(disk, d)
        import arcade, portrait, build, movies, artwork, goldtype
        from victories import VICTORIES

        native = ROOT / "bin"
        portable = hasattr(sys, "ki_cli")
        frozen = portable or getattr(sys, "frozen", False)
        if not frozen:
            native = d / "bin"
            print("Compiling local media tools...", flush=True)
            import compile_helpers

            compile_helpers.helpers(native)
        exe = native / ("decode.exe" if os.name == "nt" else "decode")
        codec = native / ("codec.dll" if os.name == "nt" else "codec.so")
        artwork.configure(codec)
        goldtype.load(gold.read_bytes())
        print(
            "Unpacking the KI2 boot program. This can take about a minute...",
            flush=True,
        )
        ram = ki2.build_ram((parts / ki2.BOOT_ROM).read_bytes(), raw)
        print("Extracting select animations and victory clips...", flush=True)
        (d / "roster.select").write_bytes(portrait.extract(ram, raw))
        for v in VICTORIES:
            rgb = subprocess.check_output([exe], input=arcade.victory(ram, raw, v))
            if sha(rgb) != v.sha256:
                raise ValueError("Victory decode mismatch for " + v.name)
            (d / (v.name + ".rgb")).write_bytes(rgb)
        args = SimpleNamespace(rom=gold, disk=raw, chips=parts, codec=codec)
        import palette_order

        if frozen:
            palette_order.begin(native / "order.z")
        elif not frozen and os.getenv("KI_GOLD_EXPORT") == "1":
            palette_order.record()
        rom = movies.assemble(args, d, exe, ram)
        print("Installing the N64 player and checking the complete ROM...", flush=True)
        if frozen:
            palette_order.finish()
        if frozen:
            if (
                sha((d / "frames.h").read_text().encode())
                != (native / "layout.sha256").read_text().strip()
            ):
                raise ValueError(
                    "Generated media layout differs from the bundled N64 player."
                )
            code = (native / "player.bin").read_bytes().ljust(build.CODE_SIZE, b"\0")
        else:
            code = build.payload(d, False, False, native=True)
        rom[0xC00000:0xC06000] = code
        build.finalize(rom)
        if sha(rom) != TARGET:
            raise ValueError(
                "Output verification failed. No ROM written. Got " + sha(rom)
            )
        if not frozen and os.getenv("KI_GOLD_EXPORT") == "1":
            (ROOT / "bin").mkdir(exist_ok=True)
            palette_order.finish(ROOT / "bin/order.z")
            shutil.copyfile(d / "player.bin", ROOT / "bin/player.bin")
            (ROOT / "bin/layout.sha256").write_text(
                sha((d / "frames.h").read_text().encode()) + "\n"
            )
        with tempfile.TemporaryDirectory(dir=out.parent) as stage:
            ready = Path(stage) / "completed.z64"
            ready.write_bytes(rom)
            os.link(ready, out)
    print("Verified " + str(out) + "\nSHA-256 " + TARGET, flush=True)


def main():
    if len(sys.argv) == 1:
        from gui import show

        show(rebuild)
        return
    p = argparse.ArgumentParser(description=__doc__)
    for name, helptext in [
        ("gold", "Gold USA Rev 2 .z64"),
        ("ki2", "KI2 v1.4 ZIP or extracted chip folder"),
        ("disk", "KI2 .chd or raw disk"),
        ("output", "New .z64 file"),
    ]:
        p.add_argument("--" + name, type=Path, required=True, help=helptext)
    a = p.parse_args()
    try:
        rebuild(a.gold, a.ki2, a.disk, a.output)
    except Exception as e:
        p.exit(1, "Build failed. " + str(e) + "\n")


if __name__ == "__main__":
    main()
