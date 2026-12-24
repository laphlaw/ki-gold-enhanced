#!/usr/bin/env bash
# Run from a clean, committed checkout after the verified macOS export.
set -euo pipefail
: "${LZ4_SRC:?Set LZ4_SRC to the lib directory of LZ4 v1.10.0}"
: "${RUNTIMES:?Set RUNTIMES to a directory with windows and linux Python trees}"
test -f bin/order.z
test -f bin/build/generated/victory_audio_data.h
git diff --quiet HEAD || { echo "Commit the changes first" >&2; exit 1; }
mkdir -p dist
base=$(mktemp -d)
export COPYFILE_DISABLE=1
for platform in windows linux; do
  name=ki-gold-fmvs-$platform-x64
  dest="$base/$name"
  mkdir -p "$dest/bin"
  cp -R "$RUNTIMES/$platform" "$dest/python"
  git archive HEAD tools patcher.py inputs.py cli.py LICENSE README.md third_party | tar xf - -C "$dest"
  cp bin/{player.bin,layout.sha256,order.z} "$dest/bin/"
  if [ "$platform" = linux ]; then
    cc=(zig cc -target x86_64-linux-gnu.2.28)
    cxx=(zig c++ -target x86_64-linux-gnu.2.28)
    flags=(-fPIC)
    ext=.so
    exe=""
    cp ki-gold-fmvs "$dest/"
    test -x "$dest/python/bin/python3"
  else
    cc=(x86_64-w64-mingw32-gcc)
    cxx=(x86_64-w64-mingw32-g++ -static)
    flags=(-Wl,--export-all-symbols -static-libgcc)
    ext=.dll
    exe=.exe
    cp ki-gold-fmvs.cmd "$dest/"
    test -f "$dest/python/python.exe"
  fi
  "${cc[@]}" -O2 -std=c11 -Ibin -I. tools/gold/decode.c runtime/movie.c -o "$dest/bin/decode$exe"
  "${cc[@]}" -O2 -shared "${flags[@]}" -Ithird_party/vadpcm third_party/vadpcm/codec/*.c tools/gold/mtf.c "$LZ4_SRC/lz4.c" "$LZ4_SRC/lz4hc.c" -lm -o "$dest/bin/codec$ext"
  "${cxx[@]}" -std=c++17 -O2 -Ithird_party/dcs tools/gold/movie_dcs.cpp third_party/dcs/DCSDecoder{,Native}.cpp -o "$dest/bin/dcs$exe"
  if [ "$platform" = linux ]; then
    tar --no-xattrs -czf "dist/$name.tar.gz" -C "$base" "$name"
  else
    (cd "$base" && zip -qr "$name.zip" "$name")
    mv "$base/$name.zip" dist/
  fi
done
echo "Unpacked tests in $base"
