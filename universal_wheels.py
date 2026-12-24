"""Stage compatible Intel and Apple Silicon wheels for PyInstaller."""

from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import subprocess
import sys
import zipfile


def stage(wheels, out):
    for arch in ("arm64", "x86_64"):
        files = sorted(wheels.glob("*_" + arch + ".whl"))
        if len(files) != 3:
            raise ValueError(f"Expected one NumPy, SciPy and Pillow wheel for {arch}")
        for file in files:
            with zipfile.ZipFile(file) as archive:
                archive.extractall(out / arch)

    arm, intel = out / "arm64", out / "x86_64"

    def binaries(root):
        return {
            p.relative_to(root)
            for p in root.rglob("*")
            if p.suffix in (".so", ".dylib")
        }

    paths = binaries(arm)
    if paths != binaries(intel):
        raise ValueError("Wheel libraries differ across architectures")
    for p in arm.rglob("*.py"):
        other = intel / p.relative_to(arm)
        if p.read_bytes() != other.read_bytes() and p.name != "__config__.py":
            raise ValueError(f"Python sources differ for {p}")

    def merge(path):
        subprocess.run(
            ["lipo", "-create", arm / path, intel / path, "-output", arm / path],
            check=True,
        )

    with ThreadPoolExecutor(6) as workers:
        list(workers.map(merge, paths))


if __name__ == "__main__":
    stage(Path(sys.argv[1]), Path(sys.argv[2]))
