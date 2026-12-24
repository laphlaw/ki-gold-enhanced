# KI Gold Enhanced

Add **Killer Instinct 2** arcade movies to your **Killer Instinct Gold** ROM for Nintendo 64.

**[Download v1.0](https://github.com/laphlaw/ki-gold-enhanced/releases/tag/v1.0)** · [Mac (Universal 2)](https://github.com/laphlaw/ki-gold-enhanced/releases/download/v1.0/ki-gold-enhanced-mac-universal2.zip) · [Windows x64](https://github.com/laphlaw/ki-gold-enhanced/releases/download/v1.0/ki-gold-enhanced-windows-x64.zip) · [Linux x64](https://github.com/laphlaw/ki-gold-enhanced/releases/download/v1.0/ki-gold-enhanced-linux-x64.tar.gz)

- Watch 11 victory movies and 11 endings with arcade audio.
- See animated portraits on the character select screen and 10 fighter profiles in attract mode.
- Replay movies and choose alternate endings in **Movie Theater**.

Fights and team endings play as they do in the original game. In solo mode, the game picks a random ending when your fighter has more than one.

## What you need

| Patcher field | Your game files |
| --- | --- |
| KI Gold ROM (.z64) | Unmodified **Killer Instinct Gold (USA) Rev 2** (Rev B), big-endian `.z64`, 12,582,912 bytes |
| KI2 Arcade ROM (.zip) | **KI2 v1.4** `kinst2.zip` or the extracted folder |
| KI2 Arcade Disk (.chd) | `kinst2.chd` or `kinst2.raw` containing the movies |

The patcher creates a new ROM and leaves your originals untouched. Allow about 2 GiB of temporary space. Save to your computer first, then copy the ROM to your SD card.

<details>
<summary>KI2 chip list and disk formats</summary>

The ZIP or folder must contain these nine files. Merged ZIPs work too.

| Part | Files |
| --- | --- |
| Boot | `ki2-l14.u98` |
| Sound | `ki2_l1.u10`, `ki2_l1.u11`, `ki2_l1.u12`, `ki2_l1.u13` |
| Sound | `ki2_l1.u33`, `ki2_l1.u34`, `ki2_l1.u35`, `ki2_l1.u36` |

The patcher reads v4 zlib CHDs directly. For v5, add MAME’s `chdman` to your PATH or run the following command and select `kinst2.raw`.

```sh
chdman extracthd -i kinst2.chd -o kinst2.raw
```

The raw disk should be 457,673,216 bytes. See [expected chip and disk hashes](tools/assets/build_ki2_stage_pack.py).

</details>

## Build your ROM

### Mac

Requires macOS 14 or later on Intel or Apple silicon.

1. Unzip the Universal 2 package and open **KI Gold Enhanced.app**.
2. Select your KI Gold ROM, KI2 Arcade ROM and KI2 Arcade Disk.
3. Under **Save as**, choose a new filename such as `Killer Instinct Gold.z64`. Click **Build ROM**.

The app is ad hoc signed. If macOS blocks it, see [Build from source](#build-from-source).

### Windows and Linux

Extract the x64 package for your system. Open a terminal in that folder and adjust the file paths below. Use a new output filename on a drive that supports hard links, such as NTFS or ext4.

**Windows 10/11** · PowerShell or Command Prompt

```powershell
.\ki-gold-fmvs.cmd --gold "gold.z64" --ki2 "kinst2.zip" --disk "kinst2.chd" --output "Killer Instinct Gold.z64"
```

**Linux x86-64** · glibc 2.28+, zlib, libgcc and libstdc++

```sh
./ki-gold-fmvs --gold "gold.z64" --ki2 "kinst2.zip" --disk "kinst2.chd" --output "Killer Instinct Gold.z64"
```

<details>
<summary>Mac terminal command</summary>

```sh
"./KI Gold Enhanced.app/Contents/MacOS/KI Gold Enhanced" \
  --gold "gold.z64" --ki2 "kinst2.zip" --disk "kinst2.chd" \
  --output "Killer Instinct Gold.z64"
```

</details>

## Play

Open the verified ROM in Ares with 8 MiB of RDRAM, or use SummerCart on an N64 with an Expansion Pak.

Select **Movie Theater** on the title screen and press **Start**.

| Button | Action |
| --- | --- |
| Left / Right | Change tabs |
| Up / Down | Select a fighter |
| L / R | Choose a story in the Endings tab |
| A / B | Play / Back |

## Verification

The patcher saves the ROM only if its SHA-256 matches. If verification fails, check the game revisions first. The Glacius sound warning about cue 1848 is expected.

| File | SHA-256 |
| --- | --- |
| Gold USA Rev 2 | `f80cae340efadf5725cd0f75441addb9186be9860267595be2b4a2d317b05f8a` |
| Finished ROM, 65,994,752 bytes (62.9375 MiB) | `bbc0388ddc6a148eb84d9b8feae6004955e6c90f9891e9331cffa25f346953d9` |

## Build from source

Tested on Apple silicon with Python 3.14.4, Apple Command Line Tools, LZ4 1.10.0, pkg-config and libdragon’s MIPS64 toolchain (GCC 14.2.0). Adjust the toolchain path for your installation.

```sh
python3 -m venv .venv
source .venv/bin/activate
python3 -m pip install -r requirements.txt
python3 -m unittest -v
export PATH="$HOME/.local/share/libdragon/toolchain/bin:$PATH"
KI_GOLD_EXPORT=1 python3 patcher.py \
  --gold "/path/to/gold.z64" --ki2 "/path/to/kinst2.zip" \
  --disk "/path/to/kinst2.chd" --output "/path/to/new.z64"
```

For the GUI, run `python3 patcher.py` with Tk installed. Omit `KI_GOLD_EXPORT=1` unless packaging a release. Repeat the export after player or encoder changes.

### Package the Mac app

After export, use a clean virtual environment with Python 3.14 Universal 2 from python.org.

```sh
python3 -m pip install pyinstaller==6.22.3
export WHEELS="$(mktemp -d)"
export LZ4_SRC="/path/to/lz4-1.10.0/lib"
for arch in arm64 x86_64; do
  python3 -m pip download --only-binary=:all: --platform "macosx_14_0_$arch" -r requirements.txt -d "$WHEELS"
done
./package-mac.sh
codesign --verify --deep --strict "dist/KI Gold Enhanced.app"
```

### Package the Windows and Linux CLIs

Use a clean checkout with a verified export, Zig 0.13.0 and MinGW-w64 x86-64 GCC/G++. Set `LZ4_SRC` as above and point `RUNTIMES` to a folder with these two directories.

- `windows/` — Unpack Python 3.13 x64 embeddable here. Append `..` on its own line in `python313._pth`. Extract the pinned cp313 win_amd64 wheels here.
- `linux/` — Unpack uv’s CPython 3.13.12 x86_64 GNU runtime here. Preserve symlinks and permissions. Extract the pinned cp313 manylinux_2_28_x86_64 wheels into `lib/python3.13/site-packages/`.

```sh
python3 compile_helpers.py
./package-cli.sh
```

### Test a release

1. Build `source.z64` from extracted chips and a raw disk. Build `app.z64` from the ZIP and CHD.
2. Run `cmp source.z64 app.z64` and check the [SHA-256](#verification).
3. Switch Jago’s stories with **R** in Movie Theater. Beat Gargos solo and check that the victory clip, ending, stills and credits play once without the story selector.

<details>
<summary>Test a Windows or Linux checkout from a Git bundle</summary>

Run `git bundle create ki-gold-enhanced.bundle main`. Transfer the bundle and matching release archive to the test machine.

Run `git clone -b main ki-gold-enhanced.bundle repo`. Extract the archive separately and copy its `python` and `bin` folders into `repo`. Run the [platform command](#windows-and-linux) from that checkout.

</details>
