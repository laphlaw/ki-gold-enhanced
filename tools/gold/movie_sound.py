"""Convert local KI2 frame cues into a separate Gold-compatible movie sound bank."""

import os
import struct
import subprocess
from pathlib import Path
import numpy as np
from sound import Codec, append, put, resample, DATA, FX, word
from victories import VICTORIES
from ending_holds import HOLDS


def timings(id):
    return HOLDS[VICTORIES[id % 11].arcade_id] if id >= 11 else VICTORIES[id].holds


def bank(rom, work, chips, program, codec_path, report, complete=False, hq=False):
    ctl = bytearray(rom[FX:DATA])
    instrument = word(ctl, word(ctl, 4) + 12)
    struct.pack_into(">H", ctl, instrument + 14, 22)
    put(ctl, instrument + 16 + 4 * 22, 0)
    codec = Codec(codec_path)
    for id in range(22):
        v = VICTORIES[id % 11]
        row = 0x3B7F4 + 16 * (v.arcade_id + (15 if id >= 11 else 0))
        holds = list(map(int, timings(id)))
        at = struct.unpack_from("<I", program, row + 4)[0] - 0x88000000

        cues = []
        while True:
            frame, command = struct.unpack_from("<hH", program, at)
            if frame < 0:
                break
            assert frame < len(holds)
            cues.append((round(sum(holds[:frame]) * 31250 / 60), command))
            at += 4
        samples = round((sum(holds) + (55 if id >= 11 else 0)) * 31250 / 60)
        schedule = work / f"{id}.cues"
        schedule.write_text("".join(f"{t} {c}\n" for t, c in sorted(cues)))
        pcm = work / f"{id}.pcm"
        # Keep the C++ helper's narrow argv independent of the Windows user path.
        decoder = codec_path.parent / ("dcs.exe" if os.name == "nt" else "dcs")
        subprocess.run(
            [
                decoder.resolve(),
                os.path.relpath(chips, work),
                schedule.name,
                "180",
                str(samples),
                pcm.name,
            ],
            cwd=work,
            check=True,
        )
        y = resample(np.fromfile(pcm, np.int16).astype(float), 22050)
        assert np.max(abs(y)) > 10
        y *= min(5000 / np.std(y), 29600 / np.max(abs(y)))
        y[-500:] *= np.linspace(1, 0, 500)
        book, block, decoded = codec.encode(y)
        dest = append(rom, block)
        env = append(
            ctl,
            struct.pack(
                ">III4B", 0, round(len(decoded) * 1e6 / 22050), 4000, 127, 127, 0, 0
            ),
        )
        key = append(ctl, bytes.fromhex("000000003c000000"))
        pred = append(ctl, book)
        wave = append(ctl, struct.pack(">IIIII", dest - DATA, len(block), 0, 0, pred))
        snd = append(ctl, struct.pack(">IIII", env, key, wave, 0x407F0000))
        put(ctl, instrument + 16 + 4 * id, snd)
        report.append(
            dict(
                name=v.name,
                ending=11 <= id < 22,
                cues=cues,
                samples=len(decoded),
                rom=dest,
                size=len(block),
            )
        )
    ctl.extend(bytes(-len(ctl) % 16))
    return append(rom, ctl), len(ctl)
