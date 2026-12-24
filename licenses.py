"""Collect third-party notices from the environment used to freeze the app."""

from importlib.metadata import distribution
from pathlib import Path
import shutil, sys


def collect(dest):
    for package in ("scipy", "numpy", "pillow", "pyinstaller"):
        dist = distribution(package)
        for f in dist.files:
            if ".dist-info/" in str(f) and f.name.upper().startswith(
                ("LICENSE", "COPYING")
            ):
                out = dest / package / Path(*f.parts[1:])
                out.parent.mkdir(exist_ok=True, parents=True)
                shutil.copyfile(dist.locate_file(f), out)
    shutil.copyfile(
        Path(sys.base_prefix)
        / "lib"
        / f"python{sys.version_info.major}.{sys.version_info.minor}"
        / "LICENSE.txt",
        dest / "Python.txt",
    )
    for lib in ("Tcl", "Tk"):
        for notice in Path(sys.base_prefix).glob(
            f"Frameworks/{lib}.framework/Versions/*/Resources/license.terms"
        ):
            shutil.copyfile(notice, dest / (lib + ".txt"))
        for notice in (Path(sys.base_prefix) / "lib").glob(
            lib.lower() + "*/license.terms"
        ):
            shutil.copyfile(notice, dest / (lib + ".txt"))


if __name__ == "__main__":
    collect(Path("bin/notices"))
