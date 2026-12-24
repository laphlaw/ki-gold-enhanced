from pathlib import Path
import subprocess
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent / "tools/gold"))
import arcade


def helpers(d, flags=()):
    root = Path(__file__).resolve().parent
    d.mkdir(parents=True, exist_ok=True)
    arcade.build_decoder(d, flags)
    dcs = root / Path("third_party/dcs")

    def run(*args):
        subprocess.run([args[0], *flags, *args[1:]], check=True)

    run(
        "c++",
        "-std=c++17",
        "-O2",
        "-I",
        dcs,
        root / "tools/gold/movie_dcs.cpp",
        dcs / "DCSDecoder.cpp",
        dcs / "DCSDecoderNative.cpp",
        "-o",
        d / "dcs",
    )
    run(
        "cc",
        "-shared",
        "-fPIC",
        "-O2",
        "-I",
        root / "third_party/vadpcm",
        *sorted((root / "third_party/vadpcm/codec").glob("*.c")),
        root / "tools/gold/mtf.c",
        "-lm",
        "-o",
        d / "codec.so"
    )


if __name__ == "__main__":
    helpers(Path("bin"), sys.argv[1:])
