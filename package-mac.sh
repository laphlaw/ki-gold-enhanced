#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
test -f bin/order.z && test -f bin/player.bin && test -f bin/layout.sha256 || { echo 'Run a verified source build with KI_GOLD_EXPORT=1 first.'; exit 1; }
: "${LZ4_SRC:?Set LZ4_SRC to the lib directory of LZ4 1.10.0}"
: "${WHEELS:?Set WHEELS to a directory containing both sets of Mac wheels}"
stage=$(mktemp -d)
python3 universal_wheels.py "$WHEELS" "$stage"
export PYTHONPATH="$stage/arm64"
flags=(-arch arm64 -arch x86_64 -mmacosx-version-min=14.0)
python3 compile_helpers.py "${flags[@]}"
python3 licenses.py
cc "${flags[@]}" -dynamiclib -O2 -install_name @rpath/liblz4.dylib "$LZ4_SRC/lz4.c" "$LZ4_SRC/lz4hc.c" -o bin/liblz4.dylib
python3 -m PyInstaller --target-arch universal2 --clean --noconfirm --windowed --onedir --name 'KI Gold Enhanced' \
 --osx-bundle-identifier org.ki-gold-enhanced.patcher --paths tools/gold --paths tools/assets \
 --add-binary bin/dcs:bin --add-binary bin/decode:bin --add-binary bin/codec.so:bin \
 --add-binary bin/liblz4.dylib:bin --add-data bin/order.z:bin --add-data bin/player.bin:bin --add-data bin/layout.sha256:bin \
 --add-data bin/notices:licenses --add-data LICENSE:licenses --add-data third_party/dcs/LICENSE.txt:licenses/dcs \
 --add-data third_party/vadpcm/LICENSE.txt:licenses/vadpcm --add-data third_party/LZ4-LICENSE.txt:licenses \
 --exclude-module matplotlib --exclude-module pandas --exclude-module IPython --exclude-module pytest \
 patcher.py
app="dist/KI Gold Enhanced.app"
plutil -replace LSMinimumSystemVersion -string 14.0 "$app/Contents/Info.plist"
codesign --force --deep --sign - "$app"
codesign --verify --deep --strict "$app"
# Reject any thin binary, including helpers that PyInstaller does not validate.
python3 - "$app" <<'PY'
import subprocess, sys
from pathlib import Path
for path in Path(sys.argv[1]).rglob("*"):
    if path.is_symlink() or not path.is_file():
        continue
    with path.open("rb") as f:
        magic = f.read(4).hex()
    if magic in {"cafebabe", "cafebabf", "cffaedfe", "feedfacf", "cefaedfe", "feedface"}:
        subprocess.run(["lipo", path, "-verify_arch", "arm64", "x86_64"], check=True)
PY
ditto -c -k --keepParent --norsrc "$app" dist/ki-gold-enhanced-mac-universal2.zip
